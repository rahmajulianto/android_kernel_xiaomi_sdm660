#ifndef __KSU_H_KSU
#define __KSU_H_KSU
#include "compat/kernel_compat.h"

#include <linux/types.h>
#include <linux/cred.h>
#include <linux/workqueue.h>

#define KERNEL_SU_VERSION KSU_VERSION

#ifndef KSU_VERSION_FULL
#define KSU_VERSION_FULL "v0.0.0-00000000@unknown"
#endif

extern struct cred *ksu_cred;
extern bool ksu_late_loaded;
extern bool allow_shell;
extern bool ksu_hook_backend_ready;
#ifdef MODULE
extern bool ksu_bundled;
#endif
#include <linux/version.h>
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 10, 0) || defined(KSU_COMPAT_HAS_SELINUX_POLICY_STRUCT)
extern struct selinux_policy *backup_sepolicy;
#else
struct policydb;
struct sidtab;
extern struct policydb *backup_policydb;
extern struct sidtab *backup_sidtab;
#endif
extern bool ksu_no_custom_rc;

static inline int startswith(char *s, char *prefix)
{
    return strncmp(s, prefix, strlen(prefix));
}

static inline int endswith(const char *s, const char *t)
{
    size_t slen = strlen(s);
    size_t tlen = strlen(t);
    if (tlen > slen)
        return 1;
    return strcmp(s + slen - tlen, t);
}

#endif
