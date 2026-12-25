// Keep the Kerberos implementation and credential cache in the system library.
#ifdef FREESCP_GSSAPI
#include <dlfcn.h>
#include "putty.h"
#include "ssh/gssc.h"

const int ngsslibs = 3;
const char *const gsslibnames[] = {"System Kerberos", "Unavailable", "Unavailable"};
const struct keyvalwhere gsslibkeywords[] = {
    {"gssapi32", 0, -1, -1}, {"sspi", 1, -1, -1}, {"custom", 2, -1, -1}
};

static bool bind_system(struct ssh_gss_library *lib)
{
#ifdef __APPLE__
    const char *path = "/System/Library/Frameworks/GSS.framework/GSS";
#else
    const char *path = "libgssapi_krb5.so.2";
#endif
    lib->handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!lib->handle) return false;
#define BIND(fn) if (!(lib->u.gssapi.fn = (t_gss_##fn)dlsym(lib->handle, "gss_" #fn))) return false
    BIND(delete_sec_context);
    BIND(display_status);
    BIND(get_mic);
    BIND(verify_mic);
    BIND(import_name);
    BIND(init_sec_context);
    BIND(release_buffer);
    BIND(release_cred);
    BIND(release_name);
    BIND(acquire_cred);
    BIND(inquire_cred_by_mech);
#undef BIND
    lib->gsslogmsg = "Using system Kerberos";
    ssh_gssapi_bind_fns(lib);
    return true;
}

bool freescp_has_gssapi(void)
{
    struct ssh_gss_library lib = {0};
    bool ok = bind_system(&lib);
    if (lib.handle) dlclose(lib.handle);
    return ok;
}

struct ssh_gss_liblist *ssh_gss_setup(Conf *conf, LogContext *logctx)
{
    struct ssh_gss_liblist *list = snew(struct ssh_gss_liblist);
    list->libraries = snew(struct ssh_gss_library);
    memset(list->libraries, 0, sizeof(*list->libraries));
    list->nlibraries = conf_get_bool(conf, CONF_try_gssapi_auth) && bind_system(list->libraries);
    return list;
}

void ssh_gss_cleanup(struct ssh_gss_liblist *list)
{
    if (!list) return;
    if (list->libraries->handle) dlclose(list->libraries->handle);
    sfree(list->libraries);
    sfree(list);
}
#endif
