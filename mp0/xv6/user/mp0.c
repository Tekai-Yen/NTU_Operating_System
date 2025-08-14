#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/fs.h"

void traverse(char *path, char key, int *file_num, int *dir_num){
    char buf[100];
    struct dirent de;
    struct stat st;
    int count = 0;
    strcpy(buf, path);
    int len = strlen(buf);
    buf[len] = '/';
    buf[len+1] = '\0';
    int fd = open(path, 0);
    if(fd < 0){
        fprintf(2, "Cannot open %s\n", path);
        exit(1);
    }
    while(read(fd, &de, sizeof(de)) == sizeof(de)){
        count = 0;
        if(de.inum == 0 || strcmp(de.name, ".") == 0 || strcmp(de.name, "..") == 0)
            continue;
        // fprintf(1, "LEN:%d\n", strlen(de.name));
        memmove(buf+len+1, de.name, DIRSIZ);
        if(stat(buf, &st) < 0){
            fprintf(2, "Cannot stat %s\n", buf);
            continue;
        }
        fprintf(1, "%s ", buf);
        for(char *iter = buf; *iter != '\0'; iter++)
            if(*iter == key)
                count++;
        fprintf(1, "%d\n", count);
        if(st.type == T_DIR){
            (*dir_num)++;
            traverse(buf, key, file_num, dir_num);
        }
        else
            (*file_num)++;
    }
    close(fd);
}

int main(int argc, char *argv[]) {
    char root[12], key;
    strcpy(root, argv[1]);
    key = argv[2][0];
    int fd;
    fd = open(root, 0);
    if(fd < 0){
        fprintf(1, "%s [error opening dir]\n\n0 directories, 0 files\n", root);
        // close(fd);
        exit(0);
    }
    struct stat st;
    fstat(fd, &st);
    if(st.type != T_DIR){
        fprintf(1, "%s [error opening dir]\n\n0 directories, 0 files\n", root);
        close(fd);
        exit(0);
    }
    int count = 0;
    for(char *iter = root; *iter != '\0'; iter++)
        if(*iter == key)
            count++;
    close(fd);
    fprintf(1, "%s %d\n", root, count);
    int pipefd[2];
    pipe(pipefd);
    int pid = fork();
    if(pid == 0){ // child
        close(pipefd[0]);
        int file_num = 0, dir_num = 0;
        traverse(root, key, &file_num, &dir_num);
        write(pipefd[1], &file_num, sizeof(file_num));
        write(pipefd[1], &dir_num, sizeof(dir_num));
        close(pipefd[1]);
        exit(0);
    }
    else{ // parent
        close(pipefd[1]);
        int file_num, dir_num;
        read(pipefd[0], &file_num, sizeof(file_num));
        read(pipefd[0], &dir_num, sizeof(dir_num));
        close(pipefd[0]);
        wait(0);
        fprintf(1, "\n%d directories, %d files\n", dir_num, file_num);
        exit(0);
    }
}
