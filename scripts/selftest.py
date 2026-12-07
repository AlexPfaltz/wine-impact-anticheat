"""Self-test of patchkit on a synthetic Wine-like tree (no network, no Wine needed)."""
import contextlib, io, json, os, re, shutil, sys, tempfile
import patchkit as pk

HERE = os.path.dirname(os.path.abspath(__file__))
SERIES = os.path.join(HERE, '..', 'patches', 'adaptive', 'series')

OLD = r'''#include <stdarg.h>
#include "ntoskrnl_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(ntoskrnl);

static const WCHAR token_type_name[] = {'T','o','k','e','n',0};

/***********************************************************************
 *           MmBuildMdlForNonPagedPool   (NTOSKRNL.EXE.@)
 */
void WINAPI MmBuildMdlForNonPagedPool(MDL *mdl)
{
    FIXME("stub: %p\n", mdl);
}

PVOID WINAPI MmMapLockedPages( MDL *mdl, KPROCESSOR_MODE mode )
{
    return mdl->MappedSystemVa;
}

PVOID WINAPI  MmMapLockedPagesSpecifyCache(PMDLX MemoryDescriptorList, KPROCESSOR_MODE AccessMode, MEMORY_CACHING_TYPE CacheType,
                                           PVOID BaseAddress, ULONG BugCheckOnFailure, MM_PAGE_PRIORITY Priority)
{
    FIXME("(%p, %u, %u, %p, %lu, %u): stub\n", MemoryDescriptorList, AccessMode, CacheType, BaseAddress, BugCheckOnFailure, Priority);

    return NULL;
}

void WINAPI MmUnmapLockedPages( void *base, MDL *mdl )
{
    FIXME( "(%p %p_\n", base, mdl );
}

void WINAPI MmProbeAndLockPages(PMDLX MemoryDescriptorList, KPROCESSOR_MODE AccessMode, LOCK_OPERATION Operation)
{
    FIXME("(%p, %u, %u): stub\n", MemoryDescriptorList, AccessMode, Operation);
}

void WINAPI  MmUnlockPages(PMDLX MemoryDescriptorList)
{
    FIXME("(%p): stub\n", MemoryDescriptorList);
}

/***********************************************************************
 *           PsRevertToSelf   (NTOSKRNL.EXE.@)
 */
void WINAPI PsRevertToSelf(void)
{
    FIXME("\n");
}

/***********************************************************************
 *           PsSetCreateProcessNotifyRoutine   (NTOSKRNL.EXE.@)
 */
NTSTATUS WINAPI PsSetCreateProcessNotifyRoutine( PCREATE_PROCESS_NOTIFY_ROUTINE callback, BOOLEAN remove )
{
    FIXME( "stub: %p %d\n", callback, remove );
    return STATUS_SUCCESS;
}

/***********************************************************************
 *           PsSetCreateProcessNotifyRoutineEx   (NTOSKRNL.EXE.@)
 */
NTSTATUS WINAPI PsSetCreateProcessNotifyRoutineEx( PCREATE_PROCESS_NOTIFY_ROUTINE_EX callback, BOOLEAN remove )
{
    FIXME( "stub: %p %d\n", callback, remove );
    return STATUS_SUCCESS;
}

/***********************************************************************
 *           PsReferenceProcessFilePointer  (NTOSKRNL.EXE.@)
 */
NTSTATUS WINAPI PsReferenceProcessFilePointer(PEPROCESS process, FILE_OBJECT **file)
{
    FIXME("%p %p\n", process, file);
    return STATUS_NOT_IMPLEMENTED;
}

/*********************************************************************
 *           MmCopyVirtualMemory    (NTOSKRNL.@)
 */
NTSTATUS WINAPI MmCopyVirtualMemory(PEPROCESS fromprocess, void *fromaddress, PEPROCESS toprocess,
                                    void *toaddress, SIZE_T bufsize, KPROCESSOR_MODE mode,
                                    SIZE_T *copied)
{
    FIXME("stub.\n");

    *copied = 0;
    return STATUS_NOT_IMPLEMENTED;
}

void * WINAPI PsGetProcessSectionBaseAddress(PEPROCESS process)
{
    void *image_base;
    NTSTATUS status;
    SIZE_T size;
    HANDLE h;

    TRACE("process %p.\n", process);

    if ((status = ObOpenObjectByPointer(process, 0, NULL, PROCESS_ALL_ACCESS, NULL, KernelMode, &h)))
    {
        WARN("Error opening process object, status %#lx.\n", status);
        return NULL;
    }

    status = NtReadVirtualMemory(h, &process->info.PebBaseAddress->ImageBaseAddress,
            &image_base, sizeof(image_base), &size);

    NtClose(h);
    return image_base;
}

static struct _OBJECT_TYPE token_type =
{
    token_type_name
};

POBJECT_TYPE SeTokenObjectType = &token_type;

BOOL WINAPI DllMain( HINSTANCE inst, DWORD reason, LPVOID reserved )
{
    switch(reason)
    {
    case DLL_PROCESS_ATTACH:
        break;
    }
    return TRUE;
}
'''
# a newer base: fill_mdl_pfns exists, MDL half implemented, PsDereferencePrimaryToken implemented upstream
NEW = OLD.replace('''/***********************************************************************
 *           MmBuildMdlForNonPagedPool   (NTOSKRNL.EXE.@)
 */
void WINAPI MmBuildMdlForNonPagedPool(MDL *mdl)
{
    FIXME("stub: %p\\n", mdl);
}''', '''static void fill_mdl_pfns( MDL *mdl )
{
    mdl->MdlFlags |= 1;
}

/***********************************************************************
 *           MmBuildMdlForNonPagedPool   (NTOSKRNL.EXE.@)
 */
void WINAPI MmBuildMdlForNonPagedPool(MDL *mdl)
{
    TRACE("%p\\n", mdl);

    mdl->MdlFlags |= MDL_SOURCE_IS_NONPAGED_POOL;
}''').replace('''void WINAPI  MmUnlockPages(PMDLX MemoryDescriptorList)
{
    FIXME("(%p): stub\\n", MemoryDescriptorList);
}''', '''void WINAPI  MmUnlockPages(PMDLX MemoryDescriptorList)
{
    TRACE("(%p)\\n", MemoryDescriptorList);
    MemoryDescriptorList->MdlFlags &= ~MDL_PAGES_LOCKED;
}

/*********************************************************************
 *           PsDereferencePrimaryToken    (NTOSKRNL.@)
 */
void WINAPI PsDereferencePrimaryToken(PACCESS_TOKEN token)
{
    TRACE("%p\\n", token);
    ObDereferenceObject( token );
}''')

SPEC = '''@ stdcall KeGetCurrentThread()
@ stub KeSetTimeIncrement
@ stdcall MmCopyVirtualMemory(ptr ptr ptr ptr long long ptr)
@ stub PsDereferenceImpersonationToken
@ stub PsDereferencePrimaryToken
@ stub PsGetProcessCreateTimeQuadPart
@ stub PsGetProcessImageFileName
@ stdcall PsGetProcessSectionBaseAddress(ptr)
@ stdcall PsReferenceProcessFilePointer(ptr ptr)
@ stdcall PsRevertToSelf()
@ stdcall PsSetCreateProcessNotifyRoutine(ptr long)
@ stdcall PsSetCreateProcessNotifyRoutineEx(ptr long)
@ stub SeCreateClientSecurity
@ stub SeImpersonateClient
@ stub SeImpersonateClientEx
@ extern SeTokenObjectType
@ stub SeTokenType
'''
PRIV = '''struct _OBJECT_TYPE
{
    const WCHAR *name;
    void *(*constructor)( HANDLE handle );
    void (*release)( void *obj );
};

struct _EPROCESS
{
    DISPATCHER_HEADER header;
    PROCESS_BASIC_INFORMATION info;
    BOOL wow64;
};
'''
SYNC = '''
NTSTATUS WINAPI KeWaitForSingleObject( void *obj, KWAIT_REASON reason,
    KPROCESSOR_MODE mode, BOOLEAN alertable, LARGE_INTEGER *timeout )
{
    return STATUS_SUCCESS;
}
void WINAPI KeInitializeEvent( PRKEVENT event, EVENT_TYPE type, BOOLEAN state )
{
}
LONG WINAPI KeSetEvent( PRKEVENT event, KPRIORITY increment, BOOLEAN wait )
{
    return 0;
}
void WINAPI KeClearEvent( PRKEVENT event )
{
}
NTSTATUS WINAPI KeWaitForMultipleObjects(ULONG count, void *pobjs[],
    WAIT_TYPE wait_type, KWAIT_REASON reason, KPROCESSOR_MODE mode,
    BOOLEAN alertable, LARGE_INTEGER *timeout, KWAIT_BLOCK *wait_blocks)
{
    return STATUS_SUCCESS;
}
LONG WINAPI KeResetEvent( PRKEVENT event )
{
    return 0;
}
'''

SRV = '''#include <stdio.h>
#include <unistd.h>

WINE_DEFAULT_DEBUG_CHANNEL(server);

unsigned int CDECL wine_server_call( void *req_ptr )
{
    FIXME("stub\\n");
    return 0;
}

unsigned int server_wait( const union select_op *select_op, data_size_t size, UINT flags,
                          const LARGE_INTEGER *timeout )
{
    FIXME("stub\\n");
    return 0;
}
'''

def make_tree(src, with_core=False):
    t = tempfile.mkdtemp(); d = os.path.join(t, 'dlls', 'ntoskrnl.exe'); os.makedirs(d); os.makedirs(os.path.join(t, 'include', 'ddk'))
    pk.write(os.path.join(d, 'ntoskrnl.c'), src); pk.write(os.path.join(d, 'ntoskrnl.exe.spec'), SPEC)
    pk.write(os.path.join(d, 'ntoskrnl_private.h'), PRIV); pk.write(os.path.join(d, 'sync.c'), SYNC)
    os.makedirs(os.path.join(t, 'dlls', 'ntdll', 'unix'))
    pk.write(os.path.join(t, 'dlls', 'ntdll', 'unix', 'server.c'), SRV)
    return t

def overlay_series(tmp):
    """series with only the overlay/member steps (core patches need the real Wine file)"""
    keep = [l for l in open(SERIES) if l.startswith(('overlay', 'member'))]
    base = os.path.dirname(SERIES); p = os.path.join(base, '.selftest-series')
    open(p, 'w').write(''.join(keep)); return p

def check(cond, msg):
    print(('  ok   ' if cond else '  FAIL ') + msg); 
    if not cond: check.bad += 1
check.bad = 0

def main():
    ser = overlay_series(None)
    try:
        for label, src in (('old base', OLD), ('newer base', NEW)):
            print(f'== {label}')
            t = make_tree(src); rep = pk.Report()
            with contextlib.redirect_stdout(io.StringIO()) as log: pk.apply_series(t, ser, rep)
            if rep.errors: print(log.getvalue())
            c = pk.read(os.path.join(t, 'dlls/ntoskrnl.exe/ntoskrnl.c')); spec = pk.read(os.path.join(t, 'dlls/ntoskrnl.exe/ntoskrnl.exe.spec'))
            priv = pk.read(os.path.join(t, 'dlls/ntoskrnl.exe/ntoskrnl_private.h'))
            chunks = pk.chunk_text(c)
            check(rep.errors == 0, 'no failed steps')
            check(not pk.check_duplicates(chunks), 'no duplicate definitions')
            check('char image_name[15];' in priv, 'EPROCESS.image_name added')
            check('IsBadWritePtr' in c, 'MmProbeAndLockPages replaced')
            check('MDL_WRITE_OPERATION' in c, 'MmUnlockPages replaced (forced)')
            check('KeStallExecutionProcessor' in c, 'KeStallExecutionProcessor added')
            check('stub.' not in c.split('MmCopyVirtualMemory')[1][:400], 'MmCopyVirtualMemory stub replaced')
            check('ObOpenObjectByPointer(process, 0, NULL' not in c, 'old PsGetProcessSectionBaseAddress replaced (forced)')
            check('static void impact_release_token' in c and 'impact_release_token\n};' in c, 'token_type replaced in place')
            check('struct impact_process_notify;' in c, 'forward declaration of struct tag')
            check(re.search(r'static BOOL impact_get_process_command_line\([^)]*\);', c) is not None, 'forward declaration of static function')
            check(c.index('forward declarations') < c.index('token_type_name'), 'forward declarations placed after the includes')
            check('@ stdcall PsGetProcessImageFileName(ptr)' in spec, 'spec: stub -> stdcall')
            check('@ stdcall KeStallExecutionProcessor(long)' in spec, 'spec: new entry added')
            check('@ stdcall KeGetProcessorNumberFromIndex(long ptr)' in spec, 'spec: KeGetProcessorNumberFromIndex added')
            srv = pk.read(os.path.join(t, 'dlls/ntdll/unix/server.c'))
            check('impact-diag: call pid' in srv and 'impact-diag: wait pid' in srv, 'ntdll: server call/wait probes installed')
            check('static int impact_srv_diag_on(void);' in srv, 'ntdll: forward declaration of static helper')
            check(srv.count('static int impact_srv_diag_on(void)\n{') == 1, 'ntdll: helper defined exactly once')
            check('FIXME("stub' not in srv, 'ntdll: stubs replaced')
            check(srv.index('impact overlay (ntdll-server-diag.c): forward declarations') < srv.index('unsigned int CDECL wine_server_call'), 'ntdll: forward decls before first use')
            if label == 'newer base':
                check(c.count('static void fill_mdl_pfns') == 1, 'fill_mdl_pfns not duplicated')
                check(c.count('PsDereferencePrimaryToken(PACCESS_TOKEN') == 1, 'upstream PsDereferencePrimaryToken kept (not duplicated)')
                check('@ stub PsDereferencePrimaryToken' in spec, 'spec untouched for skipped function')
            else:
                check('void WINAPI PsDereferencePrimaryToken' in c, 'PsDereferencePrimaryToken added (absent upstream)')
            # idempotent: second run must not change anything nor fail
            before = c; rep2 = pk.Report()
            with contextlib.redirect_stdout(io.StringIO()): pk.apply_series(t, ser, rep2)
            check(rep2.errors == 0 and pk.read(os.path.join(t, 'dlls/ntoskrnl.exe/ntoskrnl.c')) == before, 'second run is a no-op')
        print('== patch directive')
        d = tempfile.mkdtemp(); tree = os.path.join(d, 'tree'); os.makedirs(os.path.join(tree, 'dlls', 'ntoskrnl.exe'))
        pk.write(os.path.join(tree, 'dlls', 'ntoskrnl.exe', 'ntoskrnl.c'), 'int a;\nint b;\nint c;\n')
        good = '--- a/dlls/ntoskrnl.exe/ntoskrnl.c\n+++ b/dlls/ntoskrnl.exe/ntoskrnl.c\n@@ -1,3 +1,4 @@\n int a;\n int b;\n+int added;\n int c;\n'
        bad = good.replace('int b;', 'int zzz;')
        pk.write(os.path.join(d, 'good.patch'), good); pk.write(os.path.join(d, 'bad.patch'), bad)
        for sname, body, want_err in (('s1', 'patch good.patch required\npatch good.patch required\n', 0), ('s2', 'patch bad.patch required\n', 1), ('s3', 'patch bad.patch optional\n', 0)):
            pk.write(os.path.join(d, sname), body); r = pk.Report()
            with contextlib.redirect_stdout(io.StringIO()): pk.apply_series(tree, os.path.join(d, sname), r)
            check(r.errors == want_err, f'{sname}: {body.strip().splitlines()[0]} -> errors={r.errors}')
        check(pk.read(os.path.join(tree, 'dlls', 'ntoskrnl.exe', 'ntoskrnl.c')).count('int added;') == 1, 'patch applied exactly once (second run detected as already applied)')
        print('== macro invocations without semicolon')
        mt = 'DEFINE_FASTCALL_WRAPPER(A, 8)\nDEFINE_FASTCALL_WRAPPER(B, 8)\n\nvoid WINAPI Real(void)\n{\n}\n'
        cs = [(c.kind, c.name) for c in pk.chunk_text(mt) if c.kind != 'blank']
        check(cs[-1] == ('func', 'Real') and cs[0][0] == 'pp', 'function after macro lines keeps its own name: ' + str(cs[-1]))
        check(pk.check_duplicates(pk.chunk_text(mt)) == [], 'repeated macro lines are not duplicates')
        print('== chunker')
        cs = pk.chunk_text('#define A(x) \\\n  foo(x)\nstatic int x[] = { 1, 2 };\nvoid f(int a,\n       int b)\n{\n    if (a) { b = "}"; } /* } */\n}\nDECLARE_CRITICAL_SECTION(cs);\n')
        check([ (c.kind, c.name) for c in cs if c.kind != 'blank' ] == [('pp', None), ('var', 'x'), ('func', 'f'), ('var', 'cs')], 'macros, braces in strings/comments, multi-line signatures')
    finally:
        os.remove(ser)
    print('FAILED' if check.bad else 'ALL OK'); return 1 if check.bad else 0
