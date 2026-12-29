#ifndef SHIM_STATVFS_H
#define SHIM_STATVFS_H
struct statvfs { unsigned long f_bsize, f_frsize, f_blocks, f_bfree, f_bavail; };
int statvfs(const char *caminho, struct statvfs *v);
#endif
