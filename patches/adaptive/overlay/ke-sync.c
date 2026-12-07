/* @overlay ke-sync
 * Diagnostic logging for the kernel event/wait primitives.  Wine's stock
 * KeSetEvent/KeWaitForSingleObject take a SILENT server-call path for kernel
 * objects (WaitListHead.Blink == INVALID_HANDLE_VALUE): a driver thread that
 * waits on or signals such an event blocks in read() with no log line at all.
 * The Impact/MRAC worker threads hang exactly there on Wine 11.19, so these
 * four functions are replaced with a verbatim copy of the stock body plus a
 * rate-limited FIXME to reveal who waits on what during driver init.
 * @force: KeWaitForSingleObject KeSetEvent KeInitializeEvent KeClearEvent
 */

/* diagnostic rate limiter: the driver init path is short; hot wait functions
 * get a fixed budget of logged calls so the log stays readable.  A function
 * (not a macro) so patchkit forward-declares it near the top of the file. */
static BOOL impact_sync_diag(unsigned id)
{
    static unsigned int calls[8];
    return calls[id]++ < 1000;
}

/***********************************************************************
 *           KeWaitForSingleObject   (NTOSKRNL.EXE.@)
 */
NTSTATUS WINAPI KeWaitForSingleObject( void *obj, KWAIT_REASON reason,
    KPROCESSOR_MODE mode, BOOLEAN alertable, LARGE_INTEGER *timeout )
{
    if (impact_sync_diag(0)) FIXME("obj %p reason %u alertable %u timeout %p\n", obj, reason, alertable, timeout);
    return KeWaitForMultipleObjects( 1, &obj, WaitAny, reason, mode, alertable, timeout, NULL );
}

/***********************************************************************
 *           KeInitializeEvent   (NTOSKRNL.EXE.@)
 */
void WINAPI KeInitializeEvent( PRKEVENT event, EVENT_TYPE type, BOOLEAN state )
{
    if (impact_sync_diag(1)) FIXME("event %p type %u state %u\n", event, type, state);
    event->Header.Type = type;
    event->Header.SignalState = state;
    event->Header.WaitListHead.Blink = NULL;
    event->Header.WaitListHead.Flink = NULL;
}

/***********************************************************************
 *           KeSetEvent   (NTOSKRNL.EXE.@)
 */
LONG WINAPI KeSetEvent( PRKEVENT event, KPRIORITY increment, BOOLEAN wait )
{
    HANDLE handle;
    LONG ret = 0;

    if (impact_sync_diag(2)) FIXME("event %p increment %ld wait %u\n", event, increment, wait);

    if (event->Header.WaitListHead.Blink != INVALID_HANDLE_VALUE)
    {
        EnterCriticalSection( &sync_cs );
        ret = InterlockedExchange( &event->Header.SignalState, TRUE );
        if ((handle = event->Header.WaitListHead.Blink))
            SetEvent( handle );
        LeaveCriticalSection( &sync_cs );
    }
    else
    {
        if (!ObOpenObjectByPointer( event, OBJ_KERNEL_HANDLE, NULL, EVENT_MODIFY_STATE, NULL, KernelMode, &handle ))
        {
            NtSetEvent( handle, &ret );
            NtClose( handle );
        }
        event->Header.SignalState = TRUE;
    }

    return ret;
}

/***********************************************************************
 *           KeClearEvent (NTOSKRNL.EXE.@)
 */
void WINAPI KeClearEvent( PRKEVENT event )
{
    if (impact_sync_diag(3)) FIXME("event %p\n", event);
    KeResetEvent( event );
}