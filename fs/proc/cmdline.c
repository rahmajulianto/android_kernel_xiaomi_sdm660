#include <linux/fs.h>
#include <linux/init.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/jump_label.h>
#include <linux/cred.h>
#include <linux/uidgid.h>
#include <linux/slab.h>
#include <linux/string.h>

static void sanitize_cmdline_token(char *buf, size_t buf_sz,
				   const char *key, const char *bad_val,
				   const char *good_val)
{
	char *p;
	size_t key_len = strlen(key);
	size_t bad_len = strlen(bad_val);
	size_t good_len = strlen(good_val);

	p = strstr(buf, key);
	while (p) {
		char *val = p + key_len;

		if (!strncmp(val, bad_val, bad_len) &&
		    (val[bad_len] == ' ' || val[bad_len] == '\0')) {
			size_t tail_len = strlen(val + bad_len);

			if ((val - buf) + good_len + tail_len + 1 <= buf_sz) {
				memmove(val + good_len, val + bad_len, tail_len + 1);
				memcpy(val, good_val, good_len);
			}
		}
		p = strstr(val, key);
	}
}

#ifdef CONFIG_KSU_SUSFS_SPOOF_CMDLINE_OR_BOOTCONFIG
extern struct static_key_false susfs_is_fake_cmdline_or_bootconfig_buffer_set;
extern void susfs_spoof_cmdline_or_bootconfig(struct seq_file *m);
#endif

static int cmdline_proc_show(struct seq_file *m, void *v)
{
#ifdef CONFIG_KSU_SUSFS_SPOOF_CMDLINE_OR_BOOTCONFIG
	if (static_branch_likely(&susfs_is_fake_cmdline_or_bootconfig_buffer_set)) {
		susfs_spoof_cmdline_or_bootconfig(m);
		seq_putc(m, '\n');
		return 0;
	}
#endif
	if (from_kuid(&init_user_ns, current_uid()) >= 10000U) { /* rom_stealth_clean_cmdline */
		size_t len = strlen(saved_command_line);
		size_t buf_sz = len + 32;
		char *buf = kmalloc(buf_sz, GFP_KERNEL);

		if (buf) {
			memcpy(buf, saved_command_line, len + 1);
			sanitize_cmdline_token(buf, buf_sz,
				"androidboot.verifiedbootstate=", "orange", "green");
			sanitize_cmdline_token(buf, buf_sz,
				"androidboot.verifiedbootstate=", "yellow", "green");
			sanitize_cmdline_token(buf, buf_sz,
				"androidboot.verifiedbootstate=", "red", "green");
			sanitize_cmdline_token(buf, buf_sz,
				"androidboot.vbmeta.device_state=", "unlocked", "locked");
			sanitize_cmdline_token(buf, buf_sz,
				"androidboot.flash.locked=", "0", "1");
			seq_printf(m, "%s\n", buf);
			kfree(buf);
			return 0;
		}
	}
	seq_printf(m, "%s\n", saved_command_line);
	return 0;
}

static int cmdline_proc_open(struct inode *inode, struct file *file)
{
	return single_open(file, cmdline_proc_show, NULL);
}

static const struct file_operations cmdline_proc_fops = {
	.open		= cmdline_proc_open,
	.read		= seq_read,
	.llseek		= seq_lseek,
	.release	= single_release,
};

static int __init proc_cmdline_init(void)
{
	proc_create("cmdline", 0, NULL, &cmdline_proc_fops);
	return 0;
}
fs_initcall(proc_cmdline_init);