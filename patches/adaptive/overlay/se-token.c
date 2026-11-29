/* @overlay se-token
 * SeCreateClientSecurity/SeImpersonateClient(Ex)/SeTokenType, Ps*Dereference*Token, PsRevertToSelf, token object release.
 * @force: token_type
 * @spec: stdcall SeCreateClientSecurity(ptr ptr long ptr)
 * @spec: stdcall SeImpersonateClient(ptr ptr)
 * @spec: stdcall SeImpersonateClientEx(ptr ptr)
 * @spec: stdcall SeTokenType(ptr)
 * @spec: stdcall PsDereferencePrimaryToken(ptr)
 * @spec: stdcall PsDereferenceImpersonationToken(ptr)
 */

struct _SECURITY_CLIENT_CONTEXT
{
    SECURITY_QUALITY_OF_SERVICE SecurityQos;
    PACCESS_TOKEN ClientToken;
    BOOLEAN DirectlyAccessClientToken;
    BOOLEAN DirectAccessEffectiveOnly;
    BOOLEAN ServerIsRemote;
    TOKEN_CONTROL ClientTokenControl;
};

/* the server can't map tokens to kernel objects, so keep our own handle */
struct impact_client_token
{
    HANDLE handle;
};

/* duplicate the effective token of a client thread as an impersonation token */
static NTSTATUS impact_open_client_token( PETHREAD client_thread, const SECURITY_QUALITY_OF_SERVICE *qos, HANDLE *ret )
{
    SECURITY_QUALITY_OF_SERVICE token_qos = *qos;
    OBJECT_ATTRIBUTES attr;
    HANDLE thread, process, token;
    NTSTATUS status;

    if (!(thread = OpenThread( THREAD_QUERY_INFORMATION, FALSE, HandleToUlong( client_thread->kthread.id.UniqueThread ) )))
        return STATUS_INVALID_PARAMETER;
    status = NtOpenThreadToken( thread, TOKEN_DUPLICATE | TOKEN_QUERY, TRUE, &token );
    NtClose( thread );

    if (status == STATUS_NO_TOKEN)
    {
        if (!(process = OpenProcess( PROCESS_QUERY_INFORMATION, FALSE,
                                     HandleToUlong( client_thread->kthread.id.UniqueProcess ) )))
            return STATUS_INVALID_PARAMETER;
        status = NtOpenProcessToken( process, TOKEN_DUPLICATE | TOKEN_QUERY, &token );
        NtClose( process );
    }
    if (status) return status;

    token_qos.Length = sizeof(token_qos);
    InitializeObjectAttributes( &attr, NULL, 0, NULL, NULL );
    attr.SecurityQualityOfService = &token_qos;
    status = NtDuplicateToken( token, TOKEN_ALL_ACCESS, &attr, qos->EffectiveOnly, TokenImpersonation, ret );
    NtClose( token );
    return status;
}

/***********************************************************************
 *           SeCreateClientSecurity   (NTOSKRNL.EXE.@)
 */
NTSTATUS WINAPI SeCreateClientSecurity( PETHREAD client_thread, SECURITY_QUALITY_OF_SERVICE *qos,
                                        BOOLEAN remote_session, struct _SECURITY_CLIENT_CONTEXT *context )
{
    struct impact_client_token *impact_client_token;
    HANDLE token;
    NTSTATUS status;

    TRACE( "thread %p, qos %p, remote %u, context %p\n", client_thread, qos, remote_session, context );

    if (!client_thread || !qos || !context) return STATUS_INVALID_PARAMETER;

    if ((status = impact_open_client_token( client_thread, qos, &token ))) return status;
    if (!(impact_client_token = alloc_kernel_object( SeTokenObjectType, NULL, sizeof(*impact_client_token), 1 )))
    {
        NtClose( token );
        return STATUS_NO_MEMORY;
    }
    impact_client_token->handle = token;
    context->ClientToken = impact_client_token;

    context->SecurityQos = *qos;
    context->DirectlyAccessClientToken = FALSE;
    context->DirectAccessEffectiveOnly = qos->EffectiveOnly;
    context->ServerIsRemote = remote_session;
    memset( &context->ClientTokenControl, 0, sizeof(context->ClientTokenControl) );

    return STATUS_SUCCESS;
}

/***********************************************************************
 *           SeImpersonateClientEx   (NTOSKRNL.EXE.@)
 */
NTSTATUS WINAPI SeImpersonateClientEx( struct _SECURITY_CLIENT_CONTEXT *context, PETHREAD server_thread )
{
    struct impact_client_token *impact_client_token = context->ClientToken;
    HANDLE thread = GetCurrentThread();
    NTSTATUS status;

    TRACE( "context %p, thread %p\n", context, server_thread );

    if (!impact_client_token || ObGetObjectType( impact_client_token ) != SeTokenObjectType) return STATUS_INVALID_PARAMETER;

    if (server_thread && !(thread = OpenThread( THREAD_SET_THREAD_TOKEN, FALSE,
                                                HandleToUlong( server_thread->kthread.id.UniqueThread ) )))
        status = STATUS_INVALID_PARAMETER;
    else
        status = NtSetInformationThread( thread, ThreadImpersonationToken,
                                         &impact_client_token->handle, sizeof(impact_client_token->handle) );

    if (thread && thread != GetCurrentThread()) NtClose( thread );
    return status;
}

/***********************************************************************
 *           SeImpersonateClient   (NTOSKRNL.EXE.@)
 */
void WINAPI SeImpersonateClient( struct _SECURITY_CLIENT_CONTEXT *context, PETHREAD server_thread )
{
    SeImpersonateClientEx( context, server_thread );
}

/***********************************************************************
 *           SeTokenType   (NTOSKRNL.EXE.@)
 */
TOKEN_TYPE WINAPI SeTokenType( PACCESS_TOKEN token )
{
    struct impact_client_token *impact_client_token = token;
    TOKEN_TYPE type = TokenPrimary;
    ULONG size;

    TRACE( "%p\n", token );

    if (impact_client_token && ObGetObjectType( impact_client_token ) == SeTokenObjectType)
        NtQueryInformationToken( impact_client_token->handle, TokenType, &type, sizeof(type), &size );
    return type;
}

/***********************************************************************
 *           PsDereferencePrimaryToken   (NTOSKRNL.EXE.@)
 */
void WINAPI PsDereferencePrimaryToken( PACCESS_TOKEN token )
{
    TRACE( "%p\n", token );
    if (token) ObDereferenceObject( token );
}

/***********************************************************************
 *           PsDereferenceImpersonationToken   (NTOSKRNL.EXE.@)
 */
void WINAPI PsDereferenceImpersonationToken( PACCESS_TOKEN token )
{
    TRACE( "%p\n", token );
    if (token) ObDereferenceObject( token );
}


/***********************************************************************
 *           PsRevertToSelf   (NTOSKRNL.EXE.@)
 */
void WINAPI PsRevertToSelf(void)
{
    HANDLE token = NULL;

    TRACE( "\n" );

    NtSetInformationThread( GetCurrentThread(), ThreadImpersonationToken, &token, sizeof(token) );
}




static void impact_release_token( void *obj )
{
    struct impact_client_token *token = obj;

    NtClose( token->handle );
    free_kernel_object( token );
}

static struct _OBJECT_TYPE token_type =
{
    token_type_name,
    NULL,
    impact_release_token
};
