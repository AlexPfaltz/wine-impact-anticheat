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
 * @force: KeSetPriorityThread MmGetPhysicalAddress KeEnterGuardedRegion KeLeaveGuardedRegion
 * @spec: stdcall KeSetPriorityThread(ptr long)
 * @spec: stdcall MmGetPhysicalAddress(ptr)
 * @spec: stdcall ObReferenceObjectByName(ptr long ptr long ptr long ptr ptr)
 */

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