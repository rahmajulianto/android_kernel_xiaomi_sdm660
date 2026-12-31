// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/namei.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/rculist.h>
#include <linux/task_work.h>
#include <linux/version.h>
#ifdef CONFIG_KSU_SUSFS
#include <linux/susfs.h>
#include <linux/susfs_def.h>
#endif
#include "klog.h" // IWYU pragma: keep
#include "util.h"
#include "manager/throne_tracker.h"

static void ksu_track_throne_tw_func(struct callback_head *cb)
{
    kfree(cb);
    if (current->flags & PF_EXITING)
        return;
    track_throne(false);
#if defined(CONFIG_KSU_SUSFS) && defined(CONFIG_KSU_SUSFS_PRIORITY_UID_FILTER) &&                                      \
    defined(CMD_SUSFS_SET_PRIORITY_UID_FILTER)
    susfs_parse_priority_app_strings();
#endif
}

static void ksu_defer_track_throne(void)
{
    struct callback_head *cb;

    if (!(current->flags & PF_KTHREAD)) {
        cb = kzalloc(sizeof(*cb), GFP_KERNEL);
        if (cb) {
            cb->func = ksu_track_throne_tw_func;
            if (!task_work_add(current, cb, TWA_RESUME))
                return;
            kfree(cb);
        }
    }
    pr_warn("defer track_throne failed, run it inline\n");
    track_throne(false);
}

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 8, 0)
#include <linux/fsnotify_backend.h>

#define MASK_SYSTEM (FS_CREATE | FS_MOVE | FS_EVENT_ON_CHILD)

struct watch_dir {
    const char *path;
    u32 mask;
    struct path kpath;
    struct inode *inode;
    struct fsnotify_mark *mark;
};

static struct fsnotify_group *g;

static int ksu_handle_inode_event(struct fsnotify_mark *mark, u32 mask, struct inode *inode, struct inode *dir,
                                  const struct qstr *file_name, u32 cookie)
{
    if (!file_name)
        return 0;
    if (mask & FS_ISDIR)
        return 0;
    if (file_name->len == 13 && !memcmp(file_name->name, "packages.list", 13)) {
        pr_info("packages.list detected: %d\n", mask);
        ksu_defer_track_throne();
    }
    return 0;
}

static void ksu_free_mark(struct fsnotify_mark *mark)
{
    kfree(mark);
}

static const struct fsnotify_ops ksu_ops = {
    .handle_inode_event = ksu_handle_inode_event,
    .free_mark = ksu_free_mark,
};

static int add_mark_on_inode(struct inode *inode, u32 mask, struct fsnotify_mark **out)
{
    struct fsnotify_mark *m;

    m = kzalloc(sizeof(*m), GFP_KERNEL);
    if (!m)
        return -ENOMEM;

    fsnotify_init_mark(m, g);
    m->mask = mask;

    if (fsnotify_add_inode_mark(m, inode, 0)) {
        fsnotify_put_mark(m);
        return -EINVAL;
    }
    *out = m;
    return 0;
}

static int watch_one_dir(struct watch_dir *wd)
{
    int ret = kern_path(wd->path, LOOKUP_FOLLOW, &wd->kpath);
    if (ret) {
        pr_info("path not ready: %s (%d)\n", wd->path, ret);
        return ret;
    }
    wd->inode = d_inode(wd->kpath.dentry);
    ihold(wd->inode);

    ret = add_mark_on_inode(wd->inode, wd->mask, &wd->mark);
    if (ret) {
        pr_err("Add mark failed for %s (%d)\n", wd->path, ret);
        path_put(&wd->kpath);
        iput(wd->inode);
        wd->inode = NULL;
        return ret;
    }
    pr_info("watching %s\n", wd->path);
    return 0;
}

static void unwatch_one_dir(struct watch_dir *wd)
{
    if (wd->mark) {
        fsnotify_destroy_mark(wd->mark, g);
        fsnotify_put_mark(wd->mark);
        wd->mark = NULL;
    }
    if (wd->inode) {
        iput(wd->inode);
        wd->inode = NULL;
    }
    if (wd->kpath.dentry) {
        path_put(&wd->kpath);
        memset(&wd->kpath, 0, sizeof(wd->kpath));
    }
}

static struct watch_dir g_watch = { .path = "/data/system", .mask = MASK_SYSTEM };

void ksu_observer_register_lsm_hooks(void) {}

int ksu_observer_init(void)
{
    g = fsnotify_alloc_group(&ksu_ops, 0);
    if (IS_ERR(g))
        return PTR_ERR(g);

    watch_one_dir(&g_watch);
    pr_info("observer init done\n");
    return 0;
}

void __exit ksu_observer_exit(void)
{
    unwatch_one_dir(&g_watch);
    fsnotify_destroy_group(g);
    pr_info("observer exit done\n");
}
#else
#include <linux/lsm_hooks.h>
#include <linux/key.h>
#include <linux/string.h>

static bool observer_active __read_mostly = false;

static int ksu_observer_inode_rename(struct inode *old_inode, struct dentry *old_dentry,
                                     struct inode *new_inode, struct dentry *new_dentry)
{
    if (!READ_ONCE(observer_active))
        return 0;
    if (!new_dentry || !old_dentry)
        return 0;
    if (unlikely(current_uid().val != 1000))
        return 0;
    if (new_dentry->d_name.len == 13 && !memcmp(new_dentry->d_name.name, "packages.list", 13)) {
        char buf[64];
        char *path = dentry_path_raw(new_dentry, buf, sizeof(buf));
        if (!IS_ERR(path) && !strcmp(path, "/system/packages.list")) {
            pr_info("packages.list rename detected\n");
            ksu_defer_track_throne();
        }
    }
    return 0;
}

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 8, 0) || defined(KSU_COMPAT_KEY_NEED_PERM_AS_ENUM)
static int ksu_observer_key_permission(key_ref_t key_ref, const struct cred *cred, enum key_need_perm need_perm)
#else
static int ksu_observer_key_permission(key_ref_t key_ref, const struct cred *cred, unsigned perm)
#endif
{
    if (init_session_keyring != NULL)
        return 0;
    if (strcmp(current->comm, "init"))
        return 0;
    init_session_keyring = ksu_get_session_keyring(cred);
    setup_ksu_cred_session_keyring();
    return 0;
}

static struct security_hook_list ksu_observer_lsm_hooks[] = {
    LSM_HOOK_INIT(inode_rename, ksu_observer_inode_rename),
    LSM_HOOK_INIT(key_permission, ksu_observer_key_permission),
};

static bool observer_hooks_registered __read_mostly = false;

void __init ksu_observer_register_lsm_hooks(void)
{
    if (!observer_hooks_registered) {
#if LINUX_VERSION_CODE >= KERNEL_VERSION(4, 11, 0) || defined(KSU_COMPAT_REQUIRE_PROVIDE_LSM_NAME)
        security_add_hooks(ksu_observer_lsm_hooks, ARRAY_SIZE(ksu_observer_lsm_hooks), "ksu");
#else
        security_add_hooks(ksu_observer_lsm_hooks, ARRAY_SIZE(ksu_observer_lsm_hooks));
#endif
        observer_hooks_registered = true;
        pr_info("observer: registered built-in LSM inode_rename & key_permission hooks\n");
    }
}

int ksu_observer_init(void)
{
    WRITE_ONCE(observer_active, true);
    pr_info("observer init done (lsm inode_rename backend)\n");
    return 0;
}

void __exit ksu_observer_exit(void)
{
    WRITE_ONCE(observer_active, false);
    pr_info("observer exit done\n");
}
#endif
