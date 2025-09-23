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

static int tokenize(char *line, char *argv[], int maxargs){
  int argc = 0;
  char *tok = strtok(line, " \t");
  while(tok && argc < maxargs - 1){
    argv[argc++] = tok;
    tok = strtok(NULL, " \t");
  }
  argv[argc] = NULL;
  return argc;
}

static void run_external(char *argv[]){
  pid_t pid = fork();
  if(pid == 0){
       execvp(argv[0], argv);
       perror("execvp");
      _exit(127);
  }
  else if(pid > 0){
    int status;
    waitpid(pid, &status, 0);
  }
  else{
    perror("fork");
  }
}

static int split_pipeline(char *line, char *seg[], int maxseg){
  int n = 0;
  char *start = line;
  while(n < maxseg - 1){
    char *bar = strstr(start, " | ");
    if(!bar)
      break;
    *bar = '\0';
    seg[n++] = start;
    start = bar + 3;
  }
  seg[n++] = start;
  seg[n] = NULL;
  return n;
}

static void run_pipeline(char *line){
  char *seg[4];
  int nseg = split_pipeline(line, seg, 4);

  if(nseg == 1){
    char *argv[MAXARGS];
    tokenize(seg[0], argv, MAXARGS);
    if(argv[0]){
      run_external(argv);
      return;
    }
  }
  
  char *argvs[3][MAXARGS];
  for(int i = 0; i < nseg; i++){
    tokenize(seg[i], argvs[i], MAXARGS);
  }

  int p[2][2];
  for(int i = 0; i < nseg - 1; i++){
    if(pipe(p[i]) == -1){
      perror("pipe");
      for(int j = 0; j < nseg - 1; j ++){
        close(p[j][0]);
        close(p[j][1]);
        return;
      }
    }
  }
  pid_t kids[3];

  /* 첫 번째: stdout → p[0][1] */
  kids[0] = fork();
  if (kids[0] == 0){
    if (dup2(p[0][1], STDOUT_FILENO) == -1){ perror("dup2"); _exit(127); }
    close(p[0][0]); close(p[0][1]);
    if (nseg == 3){ close(p[1][0]); close(p[1][1]); }
    execvp(argvs[0][0], argvs[0]);
    perror("execvp");
    _exit(127);
  } else if (kids[0] < 0){
    perror("fork");
  }

  if (nseg == 2){
    /* 두 번째: stdin ← p[0][0] */
    kids[1] = fork();
    if (kids[1] == 0){
      if (dup2(p[0][0], STDIN_FILENO) == -1){ perror("dup2"); _exit(127); }
      close(p[0][0]); close(p[0][1]);
      execvp(argvs[1][0], argvs[1]);
      perror("execvp");
      _exit(127);
    }
    /* 부모는 파이프 닫고 두 자식 wait */
    close(p[0][0]); close(p[0][1]);
    for (int i = 0; i < 2; i++){
      if (kids[i] > 0) waitpid(kids[i], NULL, 0);
    }
    return;
  }

  kids[1] = fork();
  if (kids[1] == 0){
    if (dup2(p[0][0], STDIN_FILENO)  == -1){ perror("dup2"); _exit(127); }
    if (dup2(p[1][1], STDOUT_FILENO) == -1){ perror("dup2"); _exit(127); }
    close(p[0][0]); close(p[0][1]);
    close(p[1][0]); close(p[1][1]);
    execvp(argvs[1][0], argvs[1]);
    perror("execvp");
    _exit(127);
  } else if (kids[1] < 0){
    perror("fork");
  }

  kids[2] = fork();
  if (kids[2] == 0){
    if (dup2(p[1][0], STDIN_FILENO) == -1){ perror("dup2"); _exit(127); }
    close(p[0][0]); close(p[0][1]);
    close(p[1][0]); close(p[1][1]);
    execvp(argvs[2][0], argvs[2]);
    perror("execvp");
    _exit(127);
  } else if (kids[2] < 0){
    perror("fork");
  }

  close(p[0][0]); close(p[0][1]);
  close(p[1][0]); close(p[1][1]);
  for (int i = 0; i < 3; i++){
    if (kids[i] > 0) waitpid(kids[i], NULL, 0);
  }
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

    char *copy_for_pipe = strdup(line);
    if (!copy_for_pipe){ perror("strdup"); continue; }
    if (strstr(copy_for_pipe, " | ") != NULL){
      run_pipeline(copy_for_pipe);
      free(copy_for_pipe);
      continue;
    }
    free(copy_for_pipe);

    char *copy = strdup(line);
    int argc = tokenize(copy, argv, MAXARGS);
    if(argc == 0){
      free(copy);
      continue;
    }
	
    if(strcmp(argv[0], "cd") == 0){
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

    else if(strcmp(argv[0], "|") == 0){

    }

    else if(strcmp(argv[0], "alias") == 0){

    }

    else if(strcmp(argv[0], "pwd") == 0 ||
            strcmp(argv[0], "cat") == 0 ||
            strcmp(argv[0], "ls") == 0 ||
            strcmp(argv[0], "grep") == 0 || 
            strcmp(argv[0], "echo") == 0 || 
            strcmp(argv[0], "wc") == 0){
      run_external(argv);
      free(copy);
      continue;
    }
  free(line);
  return 0;
  }
}
