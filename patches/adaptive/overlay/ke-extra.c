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

/* --- ObCreateObjectTypeEx: create an object type (stub) ---
 * The spec entry declares 5 parameters (ptr ptr ptr ptr long).  On i386 the
 * stdcall decoration encodes the total parameter size (5*4 = 20 bytes ->
 * ObCreateObjectTypeEx@20), so the C definition MUST have the same number of
 * parameters or the i386 ntoskrnl.exe link fails with an undefined reference. */
NTSTATUS WINAPI ObCreateObjectTypeEx(void *name, void *type, void *release, void *inheritable, ULONG flags)
{
    TRACE("%p %p %p %p %lu\n", name, type, release, inheritable, flags);
    return STATUS_SUCCESS;
}

/* --- KeRegisterProcessorChangeCallback: register processor change callback (stub) --- */
NTSTATUS WINAPI KeRegisterProcessorChangeCallback(void *callback, void *context)
{
    TRACE("%p %p\n", callback, context);
    return STATUS_SUCCESS;
}

/* --- KeSetPriorityThread: set thread priority (minimal) ---
 * Signature must match the declaration in include/ddk/wdm.h (PKTHREAD),
 * otherwise gcc rejects the conflicting types. */
KPRIORITY WINAPI KeSetPriorityThread(PKTHREAD Thread, KPRIORITY Priority)
{
    TRACE("%p %ld\n", Thread, Priority);
    return Priority;
}

/* --- MmGetPhysicalAddress: virtual->physical (minimal, returns virtual as physical) ---
 * PHYSICAL_ADDRESS is a union type: it cannot be cast from an integer type
 * directly, the value has to go through the QuadPart member. */
PHYSICAL_ADDRESS WINAPI MmGetPhysicalAddress(void *virtual_address)
{
    PHYSICAL_ADDRESS ret;

    TRACE("%p\n", virtual_address);
    /* wine does not track real physical mappings; report the virtual address as-is */
    ret.QuadPart = (ULONG_PTR)virtual_address;
    return ret;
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