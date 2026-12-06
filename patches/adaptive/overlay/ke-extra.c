/* @overlay ke-extra
 * Extra kernel routines the Impact/MRAC driver resolves via MmGetSystemRoutineAddress.
 * These are stubbed/minimal implementations so the driver's lookups succeed and calls don't fault.
 * @force: KeSetPriorityThread MmGetPhysicalAddress KeEnterGuardedRegion KeLeaveGuardedRegion
 * @spec: stdcall ExReleasePushLockExclusiveEx(ptr ptr)
 * @spec: stdcall DbgSetDebugPrintCallback(ptr)
 * @spec: stdcall -arch=!i386 HalInitializeOnResume()
 * @spec: stdcall FsRtlIsExtentDangling(ptr ptr ptr)
 * @spec: stdcall ObCreateObjectTypeEx(ptr ptr ptr ptr long)
 * @spec: stdcall KeRegisterProcessorChangeCallback(ptr ptr)
 * @spec: stdcall KeSetPriorityThread(ptr long)
 * @spec: stdcall MmGetPhysicalAddress(ptr)
 * @spec: stdcall ObReferenceObjectByName(ptr long ptr long ptr long ptr ptr)
 */

/* --- ExReleasePushLockExclusiveEx: release an exclusive push lock --- */
NTSTATUS WINAPI ExReleasePushLockExclusiveEx(void *push_lock, BOOLEAN *old_irql)
{
    TRACE("%p %p\n", push_lock, old_irql);
    if (old_irql) *old_irql = FALSE;
    return STATUS_SUCCESS;
}

/* --- DbgSetDebugPrintCallback: register a debug print callback (stub) --- */
NTSTATUS WINAPI DbgSetDebugPrintCallback(void *callback)
{
    TRACE("%p\n", callback);
    return STATUS_SUCCESS;
}

/* --- HalInitializeOnResume: HAL init on resume (stub) --- */
NTSTATUS WINAPI HalInitializeOnResume(void)
{
    return STATUS_SUCCESS;
}

/* --- FsRtlIsExtentDangling: check if an extent is dangling (stub) --- */
BOOLEAN WINAPI FsRtlIsExtentDangling(void *extent, void *record, ULONG *out)
{
    TRACE("%p %p %p\n", extent, record, out);
    if (out) *out = 0;
    return FALSE;
}

/* --- ObCreateObjectTypeEx: create an object type (stub) --- */
NTSTATUS WINAPI ObCreateObjectTypeEx(void *name, void *type, void *release, ULONG flags)
{
    TRACE("%p %p %p %lu\n", name, type, release, flags);
    return STATUS_SUCCESS;
}

/* --- KeRegisterProcessorChangeCallback: register processor change callback (stub) --- */
NTSTATUS WINAPI KeRegisterProcessorChangeCallback(void *callback, void *context)
{
    TRACE("%p %p\n", callback, context);
    return STATUS_SUCCESS;
}

/* --- KeSetPriorityThread: set thread priority (minimal) --- */
KPRIORITY WINAPI KeSetPriorityThread(void *thread, KPRIORITY priority)
{
    TRACE("%p %ld\n", thread, priority);
    if (!thread) return STATUS_INVALID_PARAMETER;
    return priority;
}

/* --- MmGetPhysicalAddress: virtual->physical (minimal, returns virtual as physical) --- */
PHYSICAL_ADDRESS WINAPI MmGetPhysicalAddress(void *virtual_address)
{
    TRACE("%p\n", virtual_address);
    /* wine does not track real physical mappings; report the virtual address as-is */
    return (PHYSICAL_ADDRESS)(UINT_PTR)virtual_address;
}

/* --- KeEnterGuardedRegion / KeLeaveGuardedRegion: guarded region (minimal stubs) --- */
void WINAPI KeEnterGuardedRegion(void)
{
    TRACE("\n");
}

void WINAPI KeLeaveGuardedRegion(void)
{
    TRACE("\n");
}