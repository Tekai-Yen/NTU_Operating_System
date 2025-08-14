#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/fcntl.h"

int
parse_mode(char *modestr, int *mode) {
  int add = 0;
  
  // 檢查是加還是減權限
  if(modestr[0] == '+')
    add = 1;
  else if(modestr[0] == '-')
    add = 0;
  else
    return -1;
  
  // 初始設置
  *mode = 0;
  
  // 解析權限字符串
  for(int i = 1; modestr[i] != '\0'; i++) {
    if(modestr[i] == 'r')
      *mode |= M_READ;
    else if(modestr[i] == 'w')
      *mode |= M_WRITE;
    else
      return -1;
  }
  
  return add;
}

int
main(int argc, char *argv[])
{
  int i, recursive = 0;
  int mode, current_mode, add;
  
  // 檢查參數數量
  if(argc < 3) {
    fprintf(2, "Usage: chmod [-R] (+|-)(r|w|rw|wr) file_name|dir_name\n");
    exit(1);
  }
  
  // 解析-R選項
  i = 1;
  if(strcmp(argv[i], "-R") == 0) {
    recursive = 1;
    i++;
  }
  
  // 檢查是否還有足夠的參數
  if(i + 1 >= argc) {
    fprintf(2, "Usage: chmod [-R] (+|-)(r|w|rw|wr) file_name|dir_name\n");
    exit(1);
  }
  
  // 解析權限字符串
  add = parse_mode(argv[i], &mode);
  if(add < 0) {
    fprintf(2, "Usage: chmod [-R] (+|-)(r|w|rw|wr) file_name|dir_name\n");
    exit(1);
  }
  
  // 遍歷所有文件/目錄
  for(i++; i < argc; i++) {
    // 獲取當前權限
    struct stat st;
    if(stat(argv[i], &st) < 0) {
      fprintf(2, "chmod: cannot chmod %s\n", argv[i]);
      continue;
    }
    
    current_mode = st.mode;
    
    // 根據add操作修改權限
    if(add)
      current_mode |= mode;
    else
      current_mode &= ~mode;
    
    // 調用系統調用
    // if(chmod(argv[i], current_mode, recursive) < 0)
    //   fprintf(2, "chmod: cannot chmod %s\n", argv[i]);
    if(recursive){}
  }
  
  exit(0);
}