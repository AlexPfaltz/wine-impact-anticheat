/* @overlay ke-extra
 * Kernel routines the Impact/MRAC driver calls directly.  Minimal
 * implementations so the calls succeed under Wine without faulting.
 *
 * NOTE: deliberately do NOT export the routines the driver probes via
 * MmGetSystemRoutineAddress for feature detection (ExReleasePushLockExclusiveEx,
 * DbgSetDebugPrintCallback, HalInitializeOnResume, FsRtlIsExtentDangling,
 * ObCreateObjectTypeEx, KeRegisterProcessorChangeCallback).  When those
 * lookups fail the driver falls back to its legacy kernel path
 * (ObRegisterCallbacks + PsSetLoadImageNotifyRoutineEx), which is the path
 * the working Wine 11.0 build exercises end-to-end.  Exporting
 * KeRegisterProcessorChangeCallback flips the driver onto a "modern" path
 * that additionally requires KeDeregisterProcessorChangeCallback; with that
 * pair inconsistent the driver's entry point fails with c000001c
 * (STATUS_INVALID_SYSTEM_SERVICE) and ZwLoadDriver aborts.
 * @force: KeSetPriorityThread MmGetPhysicalAddress KeEnterGuardedRegion KeLeaveGuardedRegion MmGetSystemRoutineAddress PsCreateSystemThread
 * @spec: stdcall KeSetPriorityThread(ptr long)
 * @spec: stdcall MmGetPhysicalAddress(ptr)
 * @spec: stdcall ObReferenceObjectByName(ptr long ptr long ptr long ptr ptr)
 * @spec: stdcall MmGetSystemRoutineAddress(ptr)
 */

/* diagnostic rate limiter: the driver init path is short, hot functions get
 * a fixed budget of logged calls so the log stays readable.  A function (not a
 * macro) so patchkit forward-declares it near the top of ntoskrnl.c. */
static BOOL impact_extra_diag(unsigned id)
{
    static unsigned int calls[8];
    return calls[id]++ < 1000;
}

/* --- KeSetPriorityThread: set thread priority (minimal) ---
 * Signature must match the declaration in include/ddk/wdm.h (PKTHREAD),
 * otherwise gcc rejects the conflicting types. */
KPRIORITY WINAPI KeSetPriorityThread(PKTHREAD Thread, KPRIORITY Priority)
{
    if (impact_extra_diag(0)) FIXME("%p %ld\n", Thread, Priority);
    return Priority;
}

/* --- MmGetPhysicalAddress: virtual->physical (minimal, returns virtual as physical) ---
 * PHYSICAL_ADDRESS is a union type: it cannot be cast from an integer type
 * directly, the value has to go through the QuadPart member. */
PHYSICAL_ADDRESS WINAPI MmGetPhysicalAddress(void *virtual_address)
{
    PHYSICAL_ADDRESS ret;

    if (impact_extra_diag(1)) FIXME("%p\n", virtual_address);
    /* wine does not track real physical mappings; report the virtual address as-is */
    ret.QuadPart = (ULONG_PTR)virtual_address;
    return ret;
}

/* --- KeEnterGuardedRegion / KeLeaveGuardedRegion: guarded region (minimal stubs) --- */
void WINAPI KeEnterGuardedRegion(void)
{
    if (impact_extra_diag(2)) FIXME("\n");
}

void WINAPI KeLeaveGuardedRegion(void)
{
    if (impact_extra_diag(3)) FIXME("\n");
}

/* --- MmGetSystemRoutineAddress: same resolution as the wine stock version,
 * but every lookup is logged (the stock version only logs failures, which
 * hides the functions the driver successfully resolves during init) --- */
PVOID WINAPI MmGetSystemRoutineAddress(PUNICODE_STRING SystemRoutineName)
{
    HMODULE hMod;
    STRING routineNameA;
    PVOID pFunc = NULL;

    static const WCHAR ntoskrnlW[] = {'n','t','o','s','k','r','n','l','.','e','x','e',0};
    static const WCHAR halW[] = {'h','a','l','.','d','l','l',0};

    if (!SystemRoutineName) return NULL;

    if (RtlUnicodeStringToAnsiString( &routineNameA, SystemRoutineName, TRUE ) == STATUS_SUCCESS)
    {
        /* We only support functions exported from ntoskrnl.exe or hal.dll */
        hMod = GetModuleHandleW( ntoskrnlW );
        pFunc = GetProcAddress( hMod, routineNameA.Buffer );
        if (!pFunc)
        {
            hMod = LoadLibraryW( halW );
            if (hMod) pFunc = GetProcAddress( hMod, routineNameA.Buffer );
        }
        RtlFreeAnsiString( &routineNameA );
    }

    if (impact_extra_diag(4)) FIXME( "%s -> %p\n", debugstr_us(SystemRoutineName), pFunc );
    return pFunc;
}

/* --- PsCreateSystemThread: same as the wine stock version, but logged.
 * The driver creates worker threads (e.g. for ObRegisterCallbacks) through
 * this; a silent failure here would stall init with no further kernel calls. */
NTSTATUS WINAPI PsCreateSystemThread(PHANDLE ThreadHandle, ULONG DesiredAccess,
                                     POBJECT_ATTRIBUTES ObjectAttributes,
                                     HANDLE ProcessHandle, PCLIENT_ID ClientId,
                                     PKSTART_ROUTINE StartRoutine, PVOID StartContext)
{
    NTSTATUS status;

    if (!ProcessHandle) ProcessHandle = GetCurrentProcess();
    status = RtlCreateUserThread(ProcessHandle, 0, FALSE, 0, 0,
                                 0, StartRoutine, StartContext,
                                 ThreadHandle, ClientId);
    if (impact_extra_diag(5))
        FIXME("start %p ctx %p proc %p handle %p -> %#lx tid %lu.%lu\n",
              StartRoutine, StartContext, ProcessHandle, ThreadHandle, status,
              ClientId ? ClientId->UniqueProcess : 0, ClientId ? ClientId->UniqueThread : 0);
    return status;
}