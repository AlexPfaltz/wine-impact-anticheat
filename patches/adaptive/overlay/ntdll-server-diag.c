/*
 * Impact/MRAC hang diagnosis: trace every server call and every wait made by
 * the anti-cheat processes (winedevice.exe hosting impactdrv1, impactsvc.exe).
 * Other processes are left untouched (filtered via /proc/self/comm) and the
 * logging is rate-limited.  Marker string: IMPACT_NTDLL_DIAG_V1
 *
 * @force: wine_server_call server_wait
 */

static int impact_srv_diag_on(void)
{
    static int enabled = -1;

    if (enabled < 0)
    {
        char comm[64];
        ssize_t n;
        int fd;

        comm[0] = '\0';
        if ((fd = open("/proc/self/comm", O_RDONLY | O_CLOEXEC)) >= 0)
        {
            n = read(fd, comm, sizeof(comm) - 1);
            close(fd);
            if (n > 0) comm[n] = '\0';
            if (!strncmp(comm, "winedevice", 10) || !strncmp(comm, "impactsvc", 9)) enabled = 1;
        }
        FIXME("impact-diag: IMPACT_NTDLL_DIAG_V1 pid %d comm '%s' active=%d\n", getpid(), comm, enabled);
    }
    return enabled;
}

static int impact_srv_diag_slot(void)
{
    static unsigned int count;
    return count++ < 8000;
}

unsigned int CDECL wine_server_call( void *req_ptr )
{
    sigset_t old_set;
    unsigned int ret;
    unsigned int req_code = req_ptr ? ((struct __server_request_info *)req_ptr)->u.req.request_header.req : 0;

    if (impact_srv_diag_on() && impact_srv_diag_slot())
        FIXME("impact-diag: call pid %d req %u\n", getpid(), req_code);
    pthread_sigmask( SIG_BLOCK, &server_block_set, &old_set );
    ret = server_call_unlocked( req_ptr );
    pthread_sigmask( SIG_SETMASK, &old_set, NULL );
    if (impact_srv_diag_on() && impact_srv_diag_slot())
        FIXME("impact-diag: call pid %d req %u ret %#x\n", getpid(), req_code, ret);
    return ret;
}

unsigned int server_wait( const union select_op *select_op, data_size_t size, UINT flags,
                          const LARGE_INTEGER *timeout )
{
    timeout_t abs_timeout = timeout ? timeout->QuadPart : TIMEOUT_INFINITE;
    unsigned int ret;
    struct user_apc apc;
    unsigned int count = size / sizeof(obj_handle_t);
    unsigned int i;

    if (impact_srv_diag_on() && impact_srv_diag_slot())
    {
        char buf[192];
        char *p = buf, *end = buf + sizeof(buf) - 1;
        p += snprintf(p, end - p, "impact-diag: wait pid %d op %u count %u flags %u to %s",
                      getpid(), (unsigned)select_op->op, count, flags, timeout ? "rel" : "INF");
        for (i = 0; i < count && p < end; i++) p += snprintf(p, end - p, " %u", select_op->wait.handles[i]);
        FIXME("%s\n", buf);
    }

    if (abs_timeout < 0)
    {
        LARGE_INTEGER now;

        NtQueryPerformanceCounter( &now, NULL );
        abs_timeout -= now.QuadPart;
    }

    ret = server_select( select_op, size, flags, abs_timeout, NULL, &apc );
    if (impact_srv_diag_on() && impact_srv_diag_slot())
        FIXME("impact-diag: wait pid %d ret %#x\n", getpid(), ret);
    if (ret == STATUS_USER_APC) return invoke_user_apc( NULL, &apc, ret );

    /* A test on Windows 2000 shows that Windows always yields during
       a wait, but a wait that is hit by an event gets a priority
       boost as well.  This seems to model that behavior the closest.  */
    if (ret == STATUS_TIMEOUT) NtYieldExecution();
    return ret;
}