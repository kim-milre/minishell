#define MAXARGS 20

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <dirent.h>
#include <sys/stat.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <limits.h>

static int parse(char *line, char *argv[], int maxargs){
  int argc = 0;
  char *tok = strtok(line, " \t");
  while(tok && argc < maxargs -1){
    argv[argc++] = tok;
    tok = strtok(NULL, " \t");
  }
  argv[argc] = NULL;
  return argc;

}


void print_permissions(mode_t mode){
  char perms[11] = "----------";

  if(S_ISDIR(mode)) perms[0] = 'd';
  if(S_ISLNK(mode)) perms[0] = 'l';

  if(mode & S_IRUSR) perms[1] = 'r';
  if(mode & S_IWUSR) perms[2] = 'w';
  if(mode & S_IXUSR) perms[3] = 'x';

  if(mode & S_IRGRP) perms[4] = 'r';
  if(mode & S_IWGRP) perms[5] = 'w';
  if(mode & S_IXGRP) perms[6] = 'x';

  if(mode & S_IROTH) perms[7] = 'r';
  if(mode & S_IWOTH) perms[8] = 'w';
  if(mode & S_IXOTH) perms[9] = 'x';

  printf("%s ", perms);
}


int main(void){
  char *line=NULL; 
  size_t cap=0;
  while(1){
    fflush(stdout);
    ssize_t n=getline(&line, &cap, stdin);
    if (n < 0) 
      break;
    if (n > 0 && line[n-1] == '\n')
      line[n-1] = '\0';
    if (strcmp(line, "quit") == 0)
      break;

    char *argv[MAXARGS];
    char *copy = strdup(line);
    int argc = parse(copy, argv, MAXARGS);
    if(argc == 0){
      free(copy);
      continue;
    }

    else if(strcmp(argv[0], "pwd") == 0){
      char cwd[PATH_MAX];
      if(getcwd(cwd, sizeof(cwd)) != NULL)
        printf("%s\n", cwd);
      else
        perror("getcwd error");
    }

    else if(strcmp(argv[0], "cd") == 0){
      if(argc == 2 && strcmp(argv[1], "~") == 0){
        const char *target = getenv("HOME");
        if(!target) 
          target = "/";
        if(chdir(target) < 0)
          perror("cd: No such file or directory");
      }
      else if(argc == 2){
        chdir(argv[1]);
      }
      free(copy);
      continue;
    }

    else if(strcmp(argv[0], "ls") == 0){
      int opt_a = 0, opt_l = 0;

      for(int i = 0; i < argc; i++){
        if(argv[i][0] == '-'){
          if(strchr(argv[i], 'a')) opt_a =1;
          if(strchr(argv[i], 'l')) opt_l =1;
        }
      }


      DIR *dir = opendir(".");
      if(!dir){
        perror("fail to ls");
        free(copy);
        continue;
      }
      struct dirent *entry;
      while((entry = readdir(dir)) != NULL){
        if(!opt_a && entry->d_name[0] == '.') continue;

        if(opt_l){
          struct stat st;
          if(stat(entry->d_name, &st) == -1){
            perror("stat");
            continue;
          }

          print_permissions(st.st_mode);
          printf("%2ld\t", (long)st.st_nlink);

          struct passwd *pw = getpwuid(st.st_uid);
          struct group *gr = getgrgid(st.st_gid);
          printf("%s\t%s\t", pw->pw_name, gr->gr_name);

          printf("%5ld\t", (long)st.st_size);

          char timebuf[64];
          strftime(timebuf, sizeof(timebuf), "%b%d %H:%M", localtime(&st.st_mtime));
          printf("%s\t", timebuf);

          printf("%s\n", entry->d_name);
        }    
        else{
          printf("%s \n", entry->d_name);
        }
      }
      closedir(dir);
      free(copy);
      continue;

    }

    else if(strcmp(argv[0], "cat") == 0){
      pid_t pid = fork();
      if(pid == 0){
        execvp(argv[0], argv);
        perror("execvp error");
        _exit(127);
      }
      else if(pid > 0){
        int status;
        waitpid(pid, &status, 0);
      }
      else{
        perror("fork error");
      }
      free(copy);
      continue;
    }
  
  }
  free(line);
  return 0;
}
