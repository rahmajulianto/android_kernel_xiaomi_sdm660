/* SPDX-License-Identifier: LGPL-2.1 OR MIT */
/*
 * stat definition for NOLIBC
 * Copyright (C) 2017-2021 Willy Tarreau <w@1wt.eu>
 */

/* make sure to include all global symbols */
#include "../nolibc.h"

#ifndef _NOLIBC_SYS_STAT_H
#define _NOLIBC_SYS_STAT_H

#include "../arch.h"
#include "../types.h"
#include "../sys.h"

/*
 * int statx(int fd, const char *path, int flags, unsigned int mask, struct statx *buf);
 * int stat(const char *path, struct stat *buf);
 * int fstatat(int fd, const char *path, struct stat *buf, int flag);
 * int fstat(int fildes, struct stat *buf);
 * int lstat(const char *path, struct stat *buf);
 */

#ifdef __NR_statx
static __attribute__((unused))
int sys_statx(int fd, const char *path, int flags, unsigned int mask, struct statx *buf)
{
	return my_syscall5(__NR_statx, fd, path, flags, mask, buf);
}

static __attribute__((unused))
int statx(int fd, const char *path, int flags, unsigned int mask, struct statx *buf)
{
	return __sysret(sys_statx(fd, path, flags, mask, buf));
}
#endif

static __attribute__((unused))
int fstatat(int fd, const char *path, struct stat *buf, int flag)
{
#ifdef __NR_statx
	struct statx statx;
	long ret;

	ret = __sysret(sys_statx(fd, path, flag | AT_NO_AUTOMOUNT, STATX_BASIC_STATS, &statx));
	if (ret == -1)
		return ret;

	buf->st_dev          = ((statx.stx_dev_minor & 0xff)
			       | (statx.stx_dev_major << 8)
			       | ((statx.stx_dev_minor & ~0xff) << 12));
	buf->st_ino          = statx.stx_ino;
	buf->st_mode         = statx.stx_mode;
	buf->st_nlink        = statx.stx_nlink;
	buf->st_uid          = statx.stx_uid;
	buf->st_gid          = statx.stx_gid;
	buf->st_rdev         = ((statx.stx_rdev_minor & 0xff)
			       | (statx.stx_rdev_major << 8)
			       | ((statx.stx_rdev_minor & ~0xff) << 12));
	buf->st_size         = statx.stx_size;
	buf->st_blksize      = statx.stx_blksize;
	buf->st_blocks       = statx.stx_blocks;
	buf->st_atim.tv_sec  = statx.stx_atime.tv_sec;
	buf->st_atim.tv_nsec = statx.stx_atime.tv_nsec;
	buf->st_mtim.tv_sec  = statx.stx_mtime.tv_sec;
	buf->st_mtim.tv_nsec = statx.stx_mtime.tv_nsec;
	buf->st_ctim.tv_sec  = statx.stx_ctime.tv_sec;
	buf->st_ctim.tv_nsec = statx.stx_ctime.tv_nsec;

	return 0;
#elif defined(__NR_newfstatat)
	/* Linux 4.4..4.10 arm64/asm-generic struct stat layout */
	struct __ksu_kstat {
		unsigned long st_dev;
		unsigned long st_ino;
		unsigned int  st_mode;
		unsigned int  st_nlink;
		unsigned int  st_uid;
		unsigned int  st_gid;
		unsigned long st_rdev;
		unsigned long __pad1;
		long          st_size;
		int           st_blksize;
		int           __pad2;
		long          st_blocks;
		long          st_atime_sec;
		unsigned long st_atime_nsec;
		long          st_mtime_sec;
		unsigned long st_mtime_nsec;
		long          st_ctime_sec;
		unsigned long st_ctime_nsec;
		unsigned int  __unused4;
		unsigned int  __unused5;
	} kst;
	long ret = __sysret(my_syscall4(__NR_newfstatat, fd, path, &kst, flag));
	if (ret == -1)
		return ret;
	buf->st_dev          = kst.st_dev;
	buf->st_ino          = kst.st_ino;
	buf->st_mode         = kst.st_mode;
	buf->st_nlink        = kst.st_nlink;
	buf->st_uid          = kst.st_uid;
	buf->st_gid          = kst.st_gid;
	buf->st_rdev         = kst.st_rdev;
	buf->st_size         = kst.st_size;
	buf->st_blksize      = kst.st_blksize;
	buf->st_blocks       = kst.st_blocks;
	buf->st_atim.tv_sec  = kst.st_atime_sec;
	buf->st_atim.tv_nsec = kst.st_atime_nsec;
	buf->st_mtim.tv_sec  = kst.st_mtime_sec;
	buf->st_mtim.tv_nsec = kst.st_mtime_nsec;
	buf->st_ctim.tv_sec  = kst.st_ctime_sec;
	buf->st_ctim.tv_nsec = kst.st_ctime_nsec;
	return 0;
#else
	return __nolibc_enosys(__func__, fd, path, buf, flag);
#endif
}

static __attribute__((unused))
int stat(const char *path, struct stat *buf)
{
	return fstatat(AT_FDCWD, path, buf, 0);
}

static __attribute__((unused))
int fstat(int fildes, struct stat *buf)
{
	return fstatat(fildes, "", buf, AT_EMPTY_PATH);
}

static __attribute__((unused))
int lstat(const char *path, struct stat *buf)
{
	return fstatat(AT_FDCWD, path, buf, AT_SYMLINK_NOFOLLOW);
}

#endif /* _NOLIBC_SYS_STAT_H */
