#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/fs.h"

void print(char *name, struct stat *st) {
  char mode[3] = "--";
  
  if(st->mode & M_READ)
    mode[0] = 'r';
  if(st->mode & M_WRITE)
    mode[1] = 'w';
  
  printf("%s %d %d %d %s\n", name, st->type, st->ino, st->size, mode);
}

void ls(char *path) {
  char buf[512], *p;
  int fd;
  struct dirent de;
  struct stat st;

  // 嘗試打開文件/目錄，如果失敗則顯示錯誤訊息
  if((fd = open(path, 0)) < 0){
    fprintf(2, "ls: cannot open %s\n", path);
    return;
  }

  // 獲取文件狀態
  if(fstat(fd, &st) < 0){
    fprintf(2, "ls: cannot stat %s\n", path);
    close(fd);
    return;
  }

  switch(st.type){
  case T_SYMLINK:
    // 如果是符號連結指向文件，顯示符號連結本身的信息
    print(path, &st);
    break;
    
  case T_FILE:
    print(path, &st);
    break;

  case T_DIR:
    if(strlen(path) + 1 + DIRSIZ + 1 > sizeof buf){
      printf("ls: path too long\n");
      break;
    }
    strcpy(buf, path);
    p = buf+strlen(buf);
    *p++ = '/';
    while(read(fd, &de, sizeof(de)) == sizeof(de)){
      if(de.inum == 0)
        continue;
      memmove(p, de.name, DIRSIZ);
      p[DIRSIZ] = 0;
      if(stat(buf, &st) < 0){
        printf("ls: cannot stat %s\n", buf);
        continue;
      }
      print(buf, &st);
    }
    break;
  }
  close(fd);
}

int main(int argc, char *argv[]) {
  int i;

  if(argc < 2){
    ls(".");
    exit(0);
  }
  for(i=1; i<argc; i++)
    ls(argv[i]);
  exit(0);
}