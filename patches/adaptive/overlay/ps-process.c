/* @overlay ps-process
 * Process info/time/image, PsReferenceProcessFilePointer, MmCopyVirtualMemory, process-create notifications.
 * Needs: core/0002 (image_file_marker) and EPROCESS.image_name (series: member).
 * @force: PsGetProcessImageFileName PsGetProcessCreateTimeQuadPart PsGetProcessSectionBaseAddress
 * @spec: stdcall PsGetProcessImageFileName(ptr)
 * @spec: stdcall PsGetProcessCreateTimeQuadPart(ptr)
 */

const char impact_overlay_marker[] = "IMPACT_OVERLAY_V1";

/* diagnostic rate limiter: hot per-process functions log a fixed budget of
 * calls so the driver init sequence stays visible without flooding the log.
 * A function (not a macro) so patchkit forward-declares it near the top. */
static BOOL impact_diag(unsigned id)
{
    static unsigned int calls[8];
    return calls[id]++ < 300;
}

static HANDLE impact_open_process_handle( PEPROCESS process, ACCESS_MASK access )
{
    DWORD pid = HandleToUlong( (HANDLE)process->info.UniqueProcessId );

    if (pid == GetCurrentProcessId()) return GetCurrentProcess();
    return OpenProcess( access, FALSE, pid );
}

static void impact_close_process_handle( HANDLE handle )
{
    if (handle && handle != GetCurrentProcess()) NtClose( handle );
}

/* returns the Win32 image path of a process, allocated from the process heap */
static WCHAR *impact_get_process_image_path( PEPROCESS process )
{
    UNICODE_STRING *name;
    ULONG size = sizeof(*name) + MAX_PATH * sizeof(WCHAR);
    WCHAR *ret = NULL;
    HANDLE handle;

    NTSTATUS status = STATUS_NO_MEMORY;

    if (!(handle = impact_open_process_handle( process, PROCESS_QUERY_LIMITED_INFORMATION )))
    {
        WARN( "failed to open process %p, error %lu\n", (HANDLE)process->info.UniqueProcessId, GetLastError() );
        return NULL;
    }
    if ((name = HeapAlloc( GetProcessHeap(), 0, size )) &&
        !(status = NtQueryInformationProcess( handle, ProcessImageFileNameWin32, name, size, NULL )) &&
        name->Length && (ret = HeapAlloc( GetProcessHeap(), 0, name->Length + sizeof(WCHAR) )))
    {
        memcpy( ret, name->Buffer, name->Length );
        ret[name->Length / sizeof(WCHAR)] = 0;
    }
    if (!ret) TRACE( "no image name for process %p yet, status %#lx\n", (HANDLE)process->info.UniqueProcessId, status );
    HeapFree( GetProcessHeap(), 0, name );
    impact_close_process_handle( handle );
    return ret;
}

/*********************************************************************
 *           PsGetProcessImageFileName  (NTOSKRNL.@)
 */
const char * WINAPI PsGetProcessImageFileName( PEPROCESS process )
{
    if (impact_diag(0)) FIXME( "%p\n", process );

    if (!process->image_name[0])
    {
        WCHAR *path, *name;

        if (!(path = impact_get_process_image_path( process ))) return (const char *)process->image_name;
        name = wcsrchr( path, '\\' ) ? wcsrchr( path, '\\' ) + 1 : path;
        /* the kernel keeps only the first 15 characters */
        WideCharToMultiByte( CP_ACP, 0, name, -1, process->image_name, sizeof(process->image_name), NULL, NULL );
        process->image_name[sizeof(process->image_name) - 1] = 0;
        HeapFree( GetProcessHeap(), 0, path );
    }
    return (const char *)process->image_name;
}

/*********************************************************************
 *           PsGetProcessCreateTimeQuadPart  (NTOSKRNL.@)
 */
LONGLONG WINAPI PsGetProcessCreateTimeQuadPart( PEPROCESS process )
{
    KERNEL_USER_TIMES times = {{{0}}};
    HANDLE handle;

    if (impact_diag(1)) FIXME( "%p\n", process );

    if ((handle = impact_open_process_handle( process, PROCESS_QUERY_LIMITED_INFORMATION )))
    {
        NtQueryInformationProcess( handle, ProcessTimes, &times, sizeof(times), NULL );
        impact_close_process_handle( handle );
    }
    return times.CreateTime.QuadPart;
}

/*********************************************************************
 *           PsGetProcessSectionBaseAddress  (NTOSKRNL.@)
 */
void * WINAPI PsGetProcessSectionBaseAddress( PEPROCESS process )
{
    PEB *peb = process->info.PebBaseAddress;
    void *base = NULL;
    HANDLE handle;

    if (impact_diag(2)) FIXME( "%p\n", process );

    if ((handle = impact_open_process_handle( process, PROCESS_VM_READ )))
    {
        NtReadVirtualMemory( handle, &peb->ImageBaseAddress, &base, sizeof(base), NULL );
        impact_close_process_handle( handle );
    }
    return base;
}

/* file objects of process images are not backed by the server, so they carry the
 * volume relative path only */
static FILE_OBJECT *impact_create_image_file_object( const WCHAR *path )
{
    FILE_OBJECT *file;
    const WCHAR *name = path;
    SIZE_T len;

    if (name[0] && name[1] == ':') name += 2;
    len = wcslen( name ) * sizeof(WCHAR);

    if (!(file = alloc_kernel_object( IoFileObjectType, NULL, sizeof(*file) + len + sizeof(WCHAR), 1 )))
        return NULL;
    file->Type = 5;
    file->Size = sizeof(*file);
    file->FsContext2 = (void *)&image_file_marker;
    file->FileName.Buffer = (WCHAR *)(file + 1);
    file->FileName.Length = len;
    file->FileName.MaximumLength = len + sizeof(WCHAR);
    memcpy( file->FileName.Buffer, name, len + sizeof(WCHAR) );
    return file;
}

/***********************************************************************
 *           PsReferenceProcessFilePointer  (NTOSKRNL.EXE.@)
 */
NTSTATUS WINAPI PsReferenceProcessFilePointer( PEPROCESS process, FILE_OBJECT **file )
{
    WCHAR *path;

    if (impact_diag(3)) FIXME( "%p %p\n", process, file );

    if (!(path = impact_get_process_image_path( process ))) return STATUS_UNSUCCESSFUL;
    *file = impact_create_image_file_object( path );
    HeapFree( GetProcessHeap(), 0, path );
    return *file ? STATUS_SUCCESS : STATUS_NO_MEMORY;
}

/*********************************************************************
 *           MmCopyVirtualMemory    (NTOSKRNL.@)
 */
NTSTATUS WINAPI MmCopyVirtualMemory( PEPROCESS fromprocess, void *fromaddress, PEPROCESS toprocess,
                                     void *toaddress, SIZE_T bufsize, KPROCESSOR_MODE mode,
                                     SIZE_T *copied )
{
    HANDLE from, to = NULL;
    NTSTATUS status = STATUS_SUCCESS;
    SIZE_T done = 0, chunk, size;
    char *buffer = NULL;

    if (impact_diag(4)) FIXME( "fromprocess %p, fromaddress %p, toprocess %p, toaddress %p, bufsize %Iu, mode %d, copied %p\n",
           fromprocess, fromaddress, toprocess, toaddress, bufsize, mode, copied );

    *copied = 0;
    if (!(from = impact_open_process_handle( fromprocess, PROCESS_VM_READ )) ||
        !(to = impact_open_process_handle( toprocess, PROCESS_VM_WRITE | PROCESS_VM_OPERATION )))
    {
        status = STATUS_ACCESS_DENIED;
        goto done;
    }
    if (!(buffer = HeapAlloc( GetProcessHeap(), 0, min( bufsize, 0x10000 ) )))
    {
        status = STATUS_NO_MEMORY;
        goto done;
    }

    while (done < bufsize)
    {
        chunk = min( bufsize - done, 0x10000 );
        size = 0;
        NtReadVirtualMemory( from, (char *)fromaddress + done, buffer, chunk, &size );
        if (size) NtWriteVirtualMemory( to, (char *)toaddress + done, buffer, size, &size );
        done += size;
        if (size < chunk)
        {
            status = STATUS_PARTIAL_COPY;
            break;
        }
    }
    *copied = done;

done:
    HeapFree( GetProcessHeap(), 0, buffer );
    impact_close_process_handle( from );
    impact_close_process_handle( to );
    return status;
}


/* Wine has no kernel hook for process creation; the device manager watches the
 * process list instead and reports changes shortly after they happen. */

struct impact_process_notify
{
    void   *routine;
    BOOLEAN ex;
};

struct impact_known_process
{
    HANDLE    pid;
    LONGLONG  create_time;
    PEPROCESS process;
    BOOL      pending;  /* creation not reported yet */
    unsigned int retries;
};

/* a new process gets its image name only after its loader starts */
#define IMPACT_MAX_PROCESS_NOTIFY_RETRIES 40

static struct impact_process_notify impact_process_notify[64];
static unsigned int impact_process_notify_count;
static struct impact_known_process *impact_known_processes;
static unsigned int impact_known_process_count;
static HANDLE impact_process_monitor;
DECLARE_CRITICAL_SECTION(impact_process_notify_cs);

static SYSTEM_PROCESS_INFORMATION *impact_get_process_list(void)
{
    ULONG size = 0x10000;
    void *buffer = NULL;
    NTSTATUS status;

    for (;;)
    {
        HeapFree( GetProcessHeap(), 0, buffer );
        if (!(buffer = HeapAlloc( GetProcessHeap(), 0, size ))) return NULL;
        status = NtQuerySystemInformation( SystemProcessInformation, buffer, size, &size );
        if (status != STATUS_INFO_LENGTH_MISMATCH) break;
        size *= 2;
    }
    if (status)
    {
        HeapFree( GetProcessHeap(), 0, buffer );
        return NULL;
    }
    return buffer;
}

static SYSTEM_PROCESS_INFORMATION *impact_next_process( SYSTEM_PROCESS_INFORMATION *spi )
{
    return spi->NextEntryOffset ? (SYSTEM_PROCESS_INFORMATION *)((char *)spi + spi->NextEntryOffset) : NULL;
}

static BOOL impact_get_process_command_line( PEPROCESS process, UNICODE_STRING *str )
{
    PEB *peb = process->info.PebBaseAddress;
    RTL_USER_PROCESS_PARAMETERS *params;
    UNICODE_STRING cmdline;
    HANDLE handle;
    BOOL ret = FALSE;

    if (!(handle = impact_open_process_handle( process, PROCESS_VM_READ ))) return FALSE;
    if (!NtReadVirtualMemory( handle, &peb->ProcessParameters, &params, sizeof(params), NULL ) &&
        !NtReadVirtualMemory( handle, &params->CommandLine, &cmdline, sizeof(cmdline), NULL ) &&
        (str->Buffer = HeapAlloc( GetProcessHeap(), 0, cmdline.Length + sizeof(WCHAR) )) &&
        !NtReadVirtualMemory( handle, cmdline.Buffer, str->Buffer, cmdline.Length, NULL ))
    {
        str->Length = cmdline.Length;
        str->MaximumLength = cmdline.Length + sizeof(WCHAR);
        str->Buffer[cmdline.Length / sizeof(WCHAR)] = 0;
        ret = TRUE;
    }
    impact_close_process_handle( handle );
    return ret;
}

static void impact_notify_process_created( SYSTEM_PROCESS_INFORMATION *spi, PEPROCESS process, const WCHAR *path,
                                    const struct impact_process_notify *notify, unsigned int count )
{
    UNICODE_STRING image = {0}, cmdline = {0};
    PS_CREATE_NOTIFY_INFO info;
    WCHAR *name = NULL;
    unsigned int i;

    memset( &info, 0, sizeof(info) );
    info.Size = sizeof(info);
    info.ParentProcessId = spi->ParentProcessId;
    info.CreatingThreadId.UniqueProcess = spi->ParentProcessId;
    if (path)
        RtlDosPathNameToNtPathName_U( path, &image, NULL, NULL );
    else if ((name = HeapAlloc( GetProcessHeap(), 0, spi->ProcessName.Length + sizeof(WCHAR) )))
    {
        memcpy( name, spi->ProcessName.Buffer, spi->ProcessName.Length );
        name[spi->ProcessName.Length / sizeof(WCHAR)] = 0;
        RtlCreateUnicodeString( &image, name );
        path = name;
    }
    if (path && (info.FileObject = impact_create_image_file_object( path ))) info.FileOpenNameAvailable = 1;
    impact_get_process_command_line( process, &cmdline );
    info.ImageFileName = image.Buffer ? &image : NULL;
    info.CommandLine = cmdline.Buffer ? &cmdline : NULL;

    FIXME( "process %p, pid %p, parent %p, image %s\n", process, spi->UniqueProcessId,
           spi->ParentProcessId, debugstr_us(&image) );

    for (i = 0; i < count; i++)
    {
        if (notify[i].ex)
            ((PCREATE_PROCESS_NOTIFY_ROUTINE_EX)notify[i].routine)( process, spi->UniqueProcessId, &info );
        else
            ((PCREATE_PROCESS_NOTIFY_ROUTINE)notify[i].routine)( spi->ParentProcessId, spi->UniqueProcessId, TRUE );
    }

    if (info.FileObject) ObDereferenceObject( info.FileObject );
    RtlFreeUnicodeString( &image );
    HeapFree( GetProcessHeap(), 0, cmdline.Buffer );
    HeapFree( GetProcessHeap(), 0, name );
}

static void impact_notify_process_exited( struct impact_known_process *known, const struct impact_process_notify *notify,
                                   unsigned int count )
{
    unsigned int i;

    FIXME( "process %p, pid %p\n", known->process, known->pid );

    for (i = 0; i < count; i++)
    {
        if (notify[i].ex)
        {
            if (known->process)
                ((PCREATE_PROCESS_NOTIFY_ROUTINE_EX)notify[i].routine)( known->process, known->pid, NULL );
        }
        else
        {
            HANDLE parent = known->process ? (HANDLE)known->process->info.InheritedFromUniqueProcessId : 0;
            ((PCREATE_PROCESS_NOTIFY_ROUTINE)notify[i].routine)( parent, known->pid, FALSE );
        }
    }
}

static struct impact_known_process *impact_find_known_process( struct impact_known_process *list, unsigned int count,
                                                 HANDLE pid, LONGLONG create_time )
{
    unsigned int i;

    for (i = 0; i < count; i++)
        if (list[i].pid == pid && list[i].create_time == create_time) return &list[i];
    return NULL;
}

/* compares the process list with the previous one and sends notifications,
 * impact_process_notify_cs is not held while drivers are called */
static void impact_update_process_list( BOOL notify )
{
    struct impact_process_notify routines[ARRAY_SIZE(impact_process_notify)];
    SYSTEM_PROCESS_INFORMATION *list, *spi;
    struct impact_known_process *known, *old;
    unsigned int count = 0, i, routine_count, old_count;

    if (impact_diag(5)) FIXME( "updating process list\n" );

    if (!(list = impact_get_process_list())) return;
    for (spi = list; spi; spi = impact_next_process( spi )) count++;
    if (!(known = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, count * sizeof(*known) )))
    {
        HeapFree( GetProcessHeap(), 0, list );
        return;
    }

    EnterCriticalSection( &impact_process_notify_cs );
    routine_count = impact_process_notify_count;
    memcpy( routines, impact_process_notify, routine_count * sizeof(*routines) );
    old = impact_known_processes;
    old_count = impact_known_process_count;
    LeaveCriticalSection( &impact_process_notify_cs );

    for (spi = list, i = 0; spi; spi = impact_next_process( spi ), i++)
    {
        struct impact_known_process *prev;
        WCHAR *path;

        known[i].pid = spi->UniqueProcessId;
        known[i].create_time = spi->CreationTime.QuadPart;
        if ((prev = impact_find_known_process( old, old_count, known[i].pid, known[i].create_time )))
        {
            known[i].process = prev->process;
            known[i].pending = prev->pending;
            known[i].retries = prev->retries + 1;
            prev->process = NULL;
            if (!known[i].pending) continue;
        }
        else if (!spi->UniqueProcessId || PsLookupProcessByProcessId( spi->UniqueProcessId, &known[i].process ))
            known[i].process = NULL;

        if (!notify || !known[i].process) continue;

        path = impact_get_process_image_path( known[i].process );
        if (!path && known[i].retries < IMPACT_MAX_PROCESS_NOTIFY_RETRIES)
        {
            known[i].pending = TRUE;
            continue;
        }
        known[i].pending = FALSE;
        impact_notify_process_created( spi, known[i].process, path, routines, routine_count );
        HeapFree( GetProcessHeap(), 0, path );
    }

    for (i = 0; i < old_count; i++)
    {
        if (!old[i].process) continue;
        if (notify && !old[i].pending) impact_notify_process_exited( &old[i], routines, routine_count );
        ObDereferenceObject( old[i].process );
    }

    EnterCriticalSection( &impact_process_notify_cs );
    impact_known_processes = known;
    impact_known_process_count = count;
    LeaveCriticalSection( &impact_process_notify_cs );

    HeapFree( GetProcessHeap(), 0, old );
    HeapFree( GetProcessHeap(), 0, list );
}

static DWORD CALLBACK impact_process_monitor_proc( void *arg )
{
    SetThreadDescription( GetCurrentThread(), L"wine_process_monitor" );
    FIXME( "process monitor thread started\n" );

    for (;;)
    {
        Sleep( 50 );
        impact_update_process_list( TRUE );
    }
    return 0;
}

static NTSTATUS impact_set_process_notify( void *routine, BOOLEAN ex, BOOLEAN remove )
{
    NTSTATUS status = STATUS_SUCCESS;
    BOOL start = FALSE;
    unsigned int i;

    FIXME( "%p ex=%d remove=%d\n", routine, ex, remove );

    EnterCriticalSection( &impact_process_notify_cs );
    if (remove)
    {
        for (i = 0; i < impact_process_notify_count; i++)
            if (impact_process_notify[i].routine == routine && impact_process_notify[i].ex == ex) break;
        if (i < impact_process_notify_count)
            memmove( &impact_process_notify[i], &impact_process_notify[i + 1],
                     (--impact_process_notify_count - i) * sizeof(*impact_process_notify) );
        else
            status = STATUS_PROCEDURE_NOT_FOUND;
    }
    else if (impact_process_notify_count == ARRAY_SIZE(impact_process_notify))
        status = STATUS_INVALID_PARAMETER;
    else
    {
        impact_process_notify[impact_process_notify_count].routine = routine;
        impact_process_notify[impact_process_notify_count].ex = ex;
        impact_process_notify_count++;
        start = !impact_process_monitor;
    }
    LeaveCriticalSection( &impact_process_notify_cs );

    if (start)
    {
        /* existing processes are not reported */
        impact_update_process_list( FALSE );
        EnterCriticalSection( &impact_process_notify_cs );
        if (!impact_process_monitor) impact_process_monitor = CreateThread( NULL, 0, impact_process_monitor_proc, NULL, 0, NULL );
        LeaveCriticalSection( &impact_process_notify_cs );
    }
    return status;
}

/***********************************************************************
 *           PsSetCreateProcessNotifyRoutine   (NTOSKRNL.EXE.@)
 */
NTSTATUS WINAPI PsSetCreateProcessNotifyRoutine( PCREATE_PROCESS_NOTIFY_ROUTINE callback, BOOLEAN remove )
{
    FIXME( "%p %d\n", callback, remove );
    return impact_set_process_notify( callback, FALSE, remove );
}

/***********************************************************************
 *           PsSetCreateProcessNotifyRoutineEx   (NTOSKRNL.EXE.@)
 */
NTSTATUS WINAPI PsSetCreateProcessNotifyRoutineEx( PCREATE_PROCESS_NOTIFY_ROUTINE_EX callback, BOOLEAN remove )
{
    FIXME( "%p %d\n", callback, remove );
    return impact_set_process_notify( callback, TRUE, remove );
}
