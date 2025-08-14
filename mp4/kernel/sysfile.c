//
// File-system system calls.
// Mostly argument checking, since we don't trust
// user code, and calls into file.c and fs.c.
//

#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "stat.h"
#include "spinlock.h"
#include "proc.h"
#include "fs.h"
#include "sleeplock.h"
#include "file.h"
#include "fcntl.h"
#include "buf.h"

// Fetch the nth word-sized system call argument as a file descriptor
// and return both the descriptor and the corresponding struct file.
static int argfd(int n, int *pfd, struct file **pf)
{
    int fd;
    struct file *f;

    if (argint(n, &fd) < 0)
        return -1;
    if (fd < 0 || fd >= NOFILE || (f = myproc()->ofile[fd]) == 0)
        return -1;
    if (pfd)
        *pfd = fd;
    if (pf)
        *pf = f;
    return 0;
}

// Allocate a file descriptor for the given file.
// Takes over file reference from caller on success.
static int fdalloc(struct file *f)
{
    int fd;
    struct proc *p = myproc();

    for (fd = 0; fd < NOFILE; fd++)
    {
        if (p->ofile[fd] == 0)
        {
            p->ofile[fd] = f;
            return fd;
        }
    }
    return -1;
}

uint64 sys_dup(void)
{
    struct file *f;
    int fd;

    if (argfd(0, 0, &f) < 0)
        return -1;
    if ((fd = fdalloc(f)) < 0)
        return -1;
    filedup(f);
    return fd;
}

uint64 sys_read(void)
{
    struct file *f;
    int n;
    uint64 p;

    if (argfd(0, 0, &f) < 0 || argint(2, &n) < 0 || argaddr(1, &p) < 0)
        return -1;
    return fileread(f, p, n);
}

uint64 sys_write(void)
{
    struct file *f;
    int n;
    uint64 p;

    if (argfd(0, 0, &f) < 0 || argint(2, &n) < 0 || argaddr(1, &p) < 0)
        return -1;

    return filewrite(f, p, n);
}

uint64 sys_close(void)
{
    int fd;
    struct file *f;

    if (argfd(0, &fd, &f) < 0)
        return -1;
    myproc()->ofile[fd] = 0;
    fileclose(f);
    return 0;
}

uint64 sys_fstat(void)
{
    struct file *f;
    uint64 st; // user pointer to struct stat

    if (argfd(0, 0, &f) < 0 || argaddr(1, &st) < 0)
        return -1;
    return filestat(f, st);
}

// Create the path new as a link to the same inode as old.
uint64 sys_link(void)
{
    char name[DIRSIZ], new[MAXPATH], old[MAXPATH];
    struct inode *dp, *ip;

    if (argstr(0, old, MAXPATH) < 0 || argstr(1, new, MAXPATH) < 0)
        return -1;

    begin_op();
    if ((ip = namei(old)) == 0)
    {
        end_op();
        return -1;
    }

    ilock(ip);
    if (ip->type == T_DIR)
    {
        iunlockput(ip);
        end_op();
        return -1;
    }

    ip->nlink++;
    iupdate(ip);
    iunlock(ip);

    if ((dp = nameiparent(new, name)) == 0)
        goto bad;
    ilock(dp);
    if (dp->dev != ip->dev || dirlink(dp, name, ip->inum) < 0)
    {
        iunlockput(dp);
        goto bad;
    }
    iunlockput(dp);
    iput(ip);

    end_op();

    return 0;

bad:
    ilock(ip);
    ip->nlink--;
    iupdate(ip);
    iunlockput(ip);
    end_op();
    return -1;
}

// Is the directory dp empty except for "." and ".." ?
static int isdirempty(struct inode *dp)
{
    int off;
    struct dirent de;

    for (off = 2 * sizeof(de); off < dp->size; off += sizeof(de))
    {
        if (readi(dp, 0, (uint64)&de, off, sizeof(de)) != sizeof(de))
            panic("isdirempty: readi");
        if (de.inum != 0)
            return 0;
    }
    return 1;
}

uint64 sys_unlink(void)
{
    struct inode *ip, *dp;
    struct dirent de;
    char name[DIRSIZ], path[MAXPATH];
    uint off;

    if (argstr(0, path, MAXPATH) < 0)
        return -1;

    begin_op();
    if ((dp = nameiparent(path, name)) == 0)
    {
        end_op();
        return -1;
    }

    ilock(dp);

    // Cannot unlink "." or "..".
    if (namecmp(name, ".") == 0 || namecmp(name, "..") == 0)
        goto bad;

    if ((ip = dirlookup(dp, name, &off)) == 0)
        goto bad;
    ilock(ip);

    if (ip->nlink < 1)
        panic("unlink: nlink < 1");
    if (ip->type == T_DIR && !isdirempty(ip))
    {
        iunlockput(ip);
        goto bad;
    }

    memset(&de, 0, sizeof(de));
    if (writei(dp, 0, (uint64)&de, off, sizeof(de)) != sizeof(de))
        panic("unlink: writei");
    if (ip->type == T_DIR)
    {
        dp->nlink--;
        iupdate(dp);
    }
    iunlockput(dp);

    ip->nlink--;
    iupdate(ip);
    iunlockput(ip);

    end_op();

    return 0;

bad:
    iunlockput(dp);
    end_op();
    return -1;
}

static struct inode *create(char *path, short type, short major, short mode)
{
    struct inode *ip, *dp;
    char name[DIRSIZ];

    if ((dp = nameiparent(path, name)) == 0)
        return 0;

    ilock(dp);

    if ((ip = dirlookup(dp, name, 0)) != 0)
    {
        iunlockput(dp);
        ilock(ip);
        if (type == T_FILE && (ip->type == T_FILE || ip->type == T_DEVICE))
            return ip;
        iunlockput(ip);
        return 0;
    }

    if ((ip = ialloc(dp->dev, type)) == 0)
        panic("create: ialloc");

    ilock(ip);
    ip->major = major;
    ip->mode = mode;
    // ip->mode = M_READ | M_WRITE; // 默認讀寫權限
    ip->nlink = 1;
    iupdate(ip);

    if (type == T_DIR)
    {                // Create . and .. entries.
        dp->nlink++; // for ".."
        iupdate(dp);
        // No ip->nlink++ for ".": avoid cyclic ref count.
        if (dirlink(ip, ".", ip->inum) < 0 || dirlink(ip, "..", dp->inum) < 0)
            panic("create dots");
    }

    if (dirlink(dp, name, ip->inum) < 0)
        panic("create: dirlink");

    iunlockput(dp);

    return ip;
}

uint64 sys_open(void)
{
    char path[MAXPATH];
    int fd, omode;
    struct file *f;
    struct inode *ip;

    if(argstr(0, path, MAXPATH) < 0 || argint(1, &omode) < 0)
        return -1;

    begin_op();

    // 嘗試獲取路徑對應的inode
    if(omode & O_CREATE){
        ip = create(path, T_FILE, 0, 0);
        if(ip == 0){
            end_op();
            return -1;
        }
        // 新創建的文件默認有讀寫權限
        ip->mode = M_READ | M_WRITE;
    } else {
        if((ip = namei(path)) == 0){
            end_op();
            return -1;
        }
        ilock(ip);
        
        // 處理符號鏈接 - 使用循環處理多層符號鏈接
        int link_count = 0;
        while(ip->type == T_SYMLINK && !(omode & O_NOACCESS) && link_count < 10) {
            char target[MAXPATH];
            memset(target, 0, MAXPATH);
            
            // 讀取符號鏈接的目標路徑
            if(readi(ip, 0, (uint64)target, 0, MAXPATH) <= 0){
                iunlockput(ip);
                end_op();
                return -1;
            }
            
            // 釋放當前inode並嘗試獲取目標inode
            iunlockput(ip);
            
            // 獲取目標路徑的inode
            if((ip = namei(target)) == 0){
                end_op();
                return -1;
            }
            
            // 鎖定新inode
            ilock(ip);
            link_count++;
        }
        
        // 檢查文件類型是否有效
        if(ip->type == T_DIR && omode != O_RDONLY && omode != O_NOACCESS){
            iunlockput(ip);
            end_op();
            return -1;
        }
    }

    // 檢查文件權限
    if((omode & O_NOACCESS) == 0) {
        // 檢查讀取權限 (O_RDONLY 通常是 0)
        if(!(omode & (O_WRONLY|O_RDWR)) && !(ip->mode & M_READ)){
            iunlockput(ip);
            end_op();
            return -1;
        }
        // 檢查寫入權限
        if((omode & O_WRONLY) && !(ip->mode & M_WRITE)){
            iunlockput(ip);
            end_op();
            return -1;
        }
        // 檢查讀寫權限
        if((omode & O_RDWR) && (!(ip->mode & M_READ) || !(ip->mode & M_WRITE))){
            iunlockput(ip);
            end_op();
            return -1;
        }
    }

    // 分配文件結構和文件描述符
    if((f = filealloc()) == 0 || (fd = fdalloc(f)) < 0){
        if(f)
            fileclose(f);
        iunlockput(ip);
        end_op();
        return -1;
    }

    // 設置文件可讀寫標誌
    if(omode & O_NOACCESS) {
        f->readable = 0;
        f->writable = 0;
    } else {
        if(omode & O_WRONLY){
            f->readable = 0;
            f->writable = 1;
        } else if(omode & O_RDWR){
            f->readable = 1;
            f->writable = 1;
        } else {
            f->readable = 1;
            f->writable = 0;
        }
    }
    
    // 如果是 O_TRUNC 且有寫權限，則截斷文件
    if((omode & O_TRUNC) && ip->type == T_FILE){
        if(f->writable) {
            itrunc(ip);
        } else {
            // 嘗試截斷但沒有寫權限
            fileclose(f);
            iunlockput(ip);
            end_op();
            return -1;
        }
    }

    f->type = FD_INODE;
    f->ip = ip;
    f->off = 0;

    iunlock(ip);
    end_op();

    return fd;
}

uint64 sys_mkdir(void)
{
    char path[MAXPATH];
    struct inode *ip;

    begin_op();
    if (argstr(0, path, MAXPATH) < 0 || (ip = create(path, T_DIR, 0, 0)) == 0)
    {
        end_op();
        return -1;
    }
    iunlockput(ip);
    end_op();
    return 0;
}

uint64 sys_mknod(void)
{
    struct inode *ip;
    char path[MAXPATH];
    int major, minor;

    begin_op();
    if ((argstr(0, path, MAXPATH)) < 0 || argint(1, &major) < 0 ||
        argint(2, &minor) < 0 ||
        (ip = create(path, T_DEVICE, major, minor)) == 0)
    {
        end_op();
        return -1;
    }
    iunlockput(ip);
    end_op();
    return 0;
}

uint64 sys_chdir(void)
{
    char path[MAXPATH];
    struct inode *ip;
    struct proc *p = myproc();

    begin_op();
    if (argstr(0, path, MAXPATH) < 0 || (ip = namei(path)) == 0)
    {
        end_op();
        return -1;
    }
    ilock(ip);
    if (ip->type != T_DIR)
    {
        iunlockput(ip);
        end_op();
        return -1;
    }
    iunlock(ip);
    iput(p->cwd);
    end_op();
    p->cwd = ip;
    return 0;
}

uint64 sys_exec(void)
{
    char path[MAXPATH], *argv[MAXARG];
    int i;
    uint64 uargv, uarg;

    if (argstr(0, path, MAXPATH) < 0 || argaddr(1, &uargv) < 0)
    {
        return -1;
    }
    memset(argv, 0, sizeof(argv));
    for (i = 0;; i++)
    {
        if (i >= NELEM(argv))
        {
            goto bad;
        }
        if (fetchaddr(uargv + sizeof(uint64) * i, (uint64 *)&uarg) < 0)
        {
            goto bad;
        }
        if (uarg == 0)
        {
            argv[i] = 0;
            break;
        }
        argv[i] = kalloc();
        if (argv[i] == 0)
            goto bad;
        if (fetchstr(uarg, argv[i], PGSIZE) < 0)
            goto bad;
    }

    int ret = exec(path, argv);

    for (i = 0; i < NELEM(argv) && argv[i] != 0; i++)
        kfree(argv[i]);

    return ret;

bad:
    for (i = 0; i < NELEM(argv) && argv[i] != 0; i++)
        kfree(argv[i]);
    return -1;
}

uint64 sys_pipe(void)
{
    uint64 fdarray; // user pointer to array of two integers
    struct file *rf, *wf;
    int fd0, fd1;
    struct proc *p = myproc();

    if (argaddr(0, &fdarray) < 0)
        return -1;
    if (pipealloc(&rf, &wf) < 0)
        return -1;
    fd0 = -1;
    if ((fd0 = fdalloc(rf)) < 0 || (fd1 = fdalloc(wf)) < 0)
    {
        if (fd0 >= 0)
            p->ofile[fd0] = 0;
        fileclose(rf);
        fileclose(wf);
        return -1;
    }
    if (copyout(p->pagetable, fdarray, (char *)&fd0, sizeof(fd0)) < 0 ||
        copyout(p->pagetable, fdarray + sizeof(fd0), (char *)&fd1,
                sizeof(fd1)) < 0)
    {
        p->ofile[fd0] = 0;
        p->ofile[fd1] = 0;
        fileclose(rf);
        fileclose(wf);
        return -1;
    }
    return 0;
}

/* TODO: Access Control & Symbolic Link */
// 遞歸處理目錄權限的輔助函數
int chmod_r(struct inode *dp, int mode, int is_add_r, int is_remove_r)
{
    struct dirent de;
    struct inode *ip;
    int off;
    
    // 非後序遍歷時，先修改當前目錄
    if(!is_remove_r) {
        dp->mode = mode;
        iupdate(dp);
    }
    
    // 如果目錄不可讀且不是添加讀權限，無法遍歷
    if(!(dp->mode & M_READ) && !is_add_r)
        return 0;
    
    // 遍歷目錄
    for(off = 0; off < dp->size; off += sizeof(de)) {
        if(readi(dp, 0, (uint64)&de, off, sizeof(de)) != sizeof(de))
            continue;
        if(de.inum == 0)
            continue;
        
        // 跳過 "." 和 ".."
        if(de.name[0] == '.' && (de.name[1] == 0 || 
            (de.name[1] == '.' && de.name[2] == 0)))
            continue;
        
        // 獲取子文件/目錄
        if((ip = dirlookup(dp, de.name, 0)) == 0)
            continue;
        
        ilock(ip);
        
        // 遞歸處理子目錄
        if(ip->type == T_DIR) {
            chmod_r(ip, mode, is_add_r, is_remove_r);
        } else {
            // 修改文件權限
            ip->mode = mode;
            iupdate(ip);
        }
        
        iunlockput(ip);
    }
    
    // 後序遍歷時，最後修改當前目錄
    if(is_remove_r) {
        dp->mode = mode;
        iupdate(dp);
    }
    
    return 0;
}

/* TODO: Access Control & Symbolic Link */
uint64 sys_chmod(void)
{
    char path[MAXPATH];
    int mode, recursive = 0;
    struct inode *ip;
    
    // 解析參數：路徑、模式和是否遞歸
    if(argstr(0, path, MAXPATH) < 0 || argint(1, &mode) < 0 || argint(2, &recursive) < 0)
        return -1;
    
    begin_op();
    
    // 獲取路徑對應的inode
    if((ip = namei(path)) == 0){
        end_op();
        return -1;
    }
    
    ilock(ip);
    
    // 如果是符號連接，要修改目標而不是連接本身
    if(ip->type == T_SYMLINK && !recursive) {
        char target[MAXPATH];
        memset(target, 0, MAXPATH);
        
        // 讀取連接目標
        if(readi(ip, 0, (uint64)target, 0, MAXPATH) <= 0){
            iunlockput(ip);
            end_op();
            return -1;
        }
        
        // 釋放連接inode
        iunlockput(ip);
        
        // 獲取目標inode
        if((ip = namei(target)) == 0){
            end_op();
            return -1;
        }
        
        // 鎖定目標inode
        ilock(ip);
    }
    
    // 處理遞歸操作
    if(recursive && ip->type == T_DIR) {
        int add_r = (mode & M_READ) && !(ip->mode & M_READ);  // 是否添加讀權限
        int remove_r = !(mode & M_READ) && (ip->mode & M_READ); // 是否移除讀權限
        
        // 調用遞歸輔助函數
        chmod_r(ip, mode, add_r, remove_r);
        iunlockput(ip);
    } else {
        // 非遞歸操作，直接修改權限
        ip->mode = mode;
        iupdate(ip);
        iunlockput(ip);
    }
    
    end_op();
    return 0;
}

/* TODO: Access Control & Symbolic Link */
uint64 sys_symlink(void)
{
    char target[MAXPATH], path[MAXPATH];
    struct inode *ip;

    if (argstr(0, target, MAXPATH) < 0 || argstr(1, path, MAXPATH) < 0)
        return -1;

    begin_op();

    // 檢查目標路徑是否已存在，如果存在則返回錯誤
    if ((ip = namei(path)) != 0) {
        iunlock(ip);
        end_op();
        printf("symln symlink %s %s: failed\n", target, path);
        return -1;
    }

    // 創建一個新的 inode，類型為 T_SYMLINK
    if ((ip = create(path, T_SYMLINK, 0, 0)) == 0) {
        end_op();
        return -1;
    }

    // 符號鏈接始終有讀寫權限
    ip->mode = M_READ | M_WRITE;

    // 將目標路徑寫入符號鏈接的數據塊
    if (writei(ip, 0, (uint64)target, 0, strlen(target)) != strlen(target)) {
        iunlockput(ip);
        end_op();
        return -1;
    }

    iunlockput(ip);
    end_op();
    return 0;
}

uint64 sys_raw_read(void)
{
    int pbn;
    uint64 user_buf_addr;
    struct buf *b;

    if (argint(0, &pbn) < 0 || argaddr(1, &user_buf_addr) < 0)
    {
        return -1;
    }

    if (pbn < 0 || pbn >= FSSIZE)
    {
        return -1;
    }

    b = bget(ROOTDEV, pbn);
    if (b == 0)
    {
        return -1;
    }

    virtio_disk_rw(b, 0);

    struct proc *p = myproc();
    if (copyout(p->pagetable, user_buf_addr, (char *)b->data, BSIZE) < 0)
    {
        brelse(b);
        return -1;
    }

    brelse(b);
    return 0;
}

uint64 sys_get_disk_lbn(void)
{
    struct file *f;
    int fd;
    int file_lbn;
    uint disk_lbn;

    if (argfd(0, &fd, &f) < 0 || argint(1, &file_lbn) < 0)
    {
        return -1;
    }

    if (!f->readable)
    {
        return -1;
    }

    struct inode *ip = f->ip;

    ilock(ip);

    disk_lbn = bmap(ip, file_lbn);

    iunlock(ip);

    return (uint64)disk_lbn;
}

uint64 sys_raw_write(void)
{
    int pbn;
    uint64 user_buf_addr;
    struct buf *b;

    if (argint(0, &pbn) < 0 || argaddr(1, &user_buf_addr) < 0)
    {
        return -1;
    }

    if (pbn < 0 || pbn >= FSSIZE)
    {
        return -1;
    }

    b = bget(ROOTDEV, pbn);
    if (b == 0)
    {
        printf("sys_raw_write: bget failed for PBN %d\n", pbn);
        return -1;
    }
    struct proc *p = myproc();
    if (copyin(p->pagetable, (char *)b->data, user_buf_addr, BSIZE) < 0)
    {
        brelse(b);
        return -1;
    }

    b->valid = 1;
    virtio_disk_rw(b, 1);
    brelse(b);

    return 0;
}
