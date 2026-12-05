/* @overlay mm-mdl
 * MDL emulation: PFN array, lock/unlock/map/unmap, KeStallExecutionProcessor.
 * Forced = always ours (older bases had stubs, newer ones only half-implement them).
 * @force: MmBuildMdlForNonPagedPool MmProbeAndLockPages MmUnlockPages MmUnmapLockedPages
 * @spec: stdcall KeStallExecutionProcessor(long)
 */

/* there is no physical memory to describe; use the virtual page numbers so
 * that the PFN array is consistent with MmGetPhysicalAddress */
static void fill_mdl_pfns( MDL *mdl )
{
    PFN_NUMBER *pfns = (PFN_NUMBER *)(mdl + 1);
    ULONG_PTR page = (ULONG_PTR)mdl->StartVa >> PAGE_SHIFT;
    SIZE_T i, count = ADDRESS_AND_SIZE_TO_SPAN_PAGES( (char *)mdl->StartVa + mdl->ByteOffset, mdl->ByteCount );

    for (i = 0; i < count; i++) pfns[i] = page + i;
}

/***********************************************************************
 *           MmBuildMdlForNonPagedPool   (NTOSKRNL.EXE.@)
 */
void WINAPI MmBuildMdlForNonPagedPool(MDL *mdl)
{
    TRACE("%p\n", mdl);

    fill_mdl_pfns( mdl );
    mdl->MdlFlags |= MDL_SOURCE_IS_NONPAGED_POOL;
    mdl->MappedSystemVa = (char *)mdl->StartVa + mdl->ByteOffset;
}

/***********************************************************************
 *           KeStallExecutionProcessor   (NTOSKRNL.EXE.@)
 */
void WINAPI KeStallExecutionProcessor( ULONG us )
{
    LARGE_INTEGER freq, start, now;

    TRACE( "%lu\n", us );

    QueryPerformanceFrequency( &freq );
    QueryPerformanceCounter( &start );
    do QueryPerformanceCounter( &now );
    while ((now.QuadPart - start.QuadPart) * 1000000 / freq.QuadPart < us);
}

/***********************************************************************
 *           MmMapLockedPagesSpecifyCache   (NTOSKRNL.EXE.@)
 */
PVOID WINAPI  MmMapLockedPagesSpecifyCache(PMDLX MemoryDescriptorList, KPROCESSOR_MODE AccessMode, MEMORY_CACHING_TYPE CacheType,
                                           PVOID BaseAddress, ULONG BugCheckOnFailure, MM_PAGE_PRIORITY Priority)
{
    TRACE("(%p, %u, %u, %p, %lu, %u)\n", MemoryDescriptorList, AccessMode, CacheType, BaseAddress, BugCheckOnFailure, Priority);

    /* drivers and their clients share one address space here, so the
     * locked pages are already visible at their original address */
    if (BaseAddress) FIXME("requested base address %p ignored\n", BaseAddress);
    return MmMapLockedPages( MemoryDescriptorList, AccessMode );
}

/***********************************************************************
 *           MmUnmapLockedPages   (NTOSKRNL.EXE.@)
 */
void WINAPI MmUnmapLockedPages( void *base, MDL *mdl )
{
    TRACE( "(%p %p)\n", base, mdl );

    if (base == mdl->MappedSystemVa)
    {
        mdl->MdlFlags &= ~MDL_MAPPED_TO_SYSTEM_VA;
        mdl->MappedSystemVa = NULL;
    }
}

/***********************************************************************
 *           MmProbeAndLockPages   (NTOSKRNL.EXE.@)
 */
void WINAPI MmProbeAndLockPages(PMDLX MemoryDescriptorList, KPROCESSOR_MODE AccessMode, LOCK_OPERATION Operation)
{
    MDL *mdl = MemoryDescriptorList;
    char *va = (char *)mdl->StartVa + mdl->ByteOffset;

    TRACE("(%p, %u, %u)\n", mdl, AccessMode, Operation);

    if (mdl->ByteCount)
    {
        if (Operation == IoReadAccess ? IsBadReadPtr( va, mdl->ByteCount )
                                      : IsBadWritePtr( va, mdl->ByteCount ))
            RtlRaiseStatus( STATUS_ACCESS_VIOLATION );
    }

    fill_mdl_pfns( mdl );
    mdl->MdlFlags |= MDL_PAGES_LOCKED;
    if (Operation != IoReadAccess) mdl->MdlFlags |= MDL_WRITE_OPERATION;
}

/***********************************************************************
 *           MmUnlockPages   (NTOSKRNL.EXE.@)
 */
void WINAPI  MmUnlockPages(PMDLX MemoryDescriptorList)
{
    TRACE("(%p)\n", MemoryDescriptorList);

    MemoryDescriptorList->MdlFlags &= ~(MDL_PAGES_LOCKED | MDL_WRITE_OPERATION);
}
