#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/utsname.h>
#include <linux/cred.h>
#include <linux/uidgid.h>
#include <linux/rom_stealth.h>

static int version_proc_show(struct seq_file *m, void *v)
{
	if (from_kuid(&init_user_ns, current_uid()) >= 10000U) { /* rom_stealth_clean_version */
		char _vbuf[256];
		rom_stealth_format_proc_version(utsname()->sysname, utsname()->release,
						utsname()->version, _vbuf, sizeof(_vbuf));
		seq_puts(m, _vbuf);
		return 0;
	}
	seq_printf(m, linux_proc_banner,
		utsname()->sysname,
		utsname()->release,
		utsname()->version);
	return 0;
}

static int version_proc_open(struct inode *inode, struct file *file)
{
	return single_open(file, version_proc_show, NULL);
}

static const struct file_operations version_proc_fops = {
	.open		= version_proc_open,
	.read		= seq_read,
	.llseek		= seq_lseek,
	.release	= single_release,
};

static int __init proc_version_init(void)
{
	proc_create("version", 0, NULL, &version_proc_fops);
	return 0;
}
fs_initcall(proc_version_init);
