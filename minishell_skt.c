#define MAXARGS 20
#define MAXALIASES 20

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

struct Alias {
  char name[64];
  char expansion[256];
};

struct Alias aliases[MAXALIASES];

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


static int aliases_count = 0;

static int find_aliases(const char *name){
  for(int i = 0; i < aliases_count; i++){
    if(strcmp(aliases[i].name, name) == 0)
      return i;
  }
  return -1;
}

static void rtrim(char *s){
  size_t n = strlen(s);
  while (n && (s[n-1]==' ' || s[n-1]=='\t')) s[--n] = '\0';
}

static char *ltrim(char *s){
  while (*s==' ' || *s=='\t') s++;
  return s;
}

static int is_forbidden_alias_name(const char *name){
  const char *builtins[] = {"cd","alias","quit",NULL};
  const char *externals[] = {"pwd","cat","ls","grep","echo","wc",NULL};
  for (int i=0; builtins[i]; i++) if (strcmp(name,builtins[i])==0) return 1;
  for (int i=0; externals[i]; i++) if (strcmp(name,externals[i])==0) return 1;
  return 0;
}

static void set_alias(const char *name, const char *expansion){
  int index  = find_aliases(name);
  if(index >= 0){
    strncpy(aliases[index].expansion, expansion, sizeof(aliases[index].expansion));
    aliases[index].expansion[sizeof(aliases[index].expansion) - 1] = '\0';
    return;
  }
  if(aliases_count < MAXALIASES){
    strncpy(aliases[aliases_count].name, name, sizeof(aliases[aliases_count].name));
    aliases[aliases_count].name[sizeof(aliases[aliases_count].name) - 1] = '\0';
    strncpy(aliases[aliases_count].expansion, expansion, sizeof(aliases[aliases_count].expansion));
    aliases[aliases_count].expansion[sizeof(aliases[aliases_count].expansion) - 1] = '\0';
    aliases_count ++;
  }
  else{
    fprintf(stderr, "alias: table full (max %d)\n", MAXALIASES);
  }
}

static int definite_alias(const char *line){
  if(strncmp(line, "alias ", 6) != 0)
    return 0;
  
  const char *p = line + 6;
  const char *eq = strchr(p, '=');
  if(!eq){
    fprintf(stderr, "alias: invalid format\n");
    return 1;
  }

  char name[64];
  size_t namelen = 0;

  while(p < eq && namelen + 1 < sizeof(name))
    name[namelen++] = *p++;
  
  name[namelen] = '\0';

  char *ln = ltrim(name);
  rtrim(ln);
  if(*ln == '\0'){
    fprintf(stderr, "alias: empty name\n");
    return 1;
  }

  if (is_forbidden_alias_name(ln)){
    fprintf(stderr,"alias: forbidden name: %s\n", ln);
    return 1;
  }
  
  const char *q1 = strchr(eq + 1, '\'');
  if (!q1){
    fprintf(stderr, "alias: missing opening quote\n");
    return 1;
  }
  const char *q2 = strchr(q1 + 1, '\'');
  if (!q2){
    fprintf(stderr, "alias: missing closing quote\n");
    return 1;
  }
  for (const char *t = q2+1; *t; t++){
    if (*t!=' ' && *t!='\t'){
      fprintf(stderr,"alias: garbage after closing quote\n");
      return 1;
    }
  }

  char expansion[256];
  size_t expansionlen = (size_t)(q2 - (q1 + 1));
  if (expansionlen >= sizeof(expansion)) expansionlen = sizeof(expansion) - 1;
  memcpy(expansion, q1 + 1, expansionlen);
  expansion[expansionlen] = '\0';

  set_alias(ln, expansion);
  return 1;
}

static int tokenize_alias(char *seg, char *argv[], int maxargs, int *expanded_flag, char **to_free1, char **to_free2){
  
  *to_free1 = NULL; *to_free2 = NULL;

  char *original = strdup(seg);
  if(!original){
    perror("strdup");
    argv[0] = NULL;
    return 0;
  }

  *to_free1 = original;

  char *origv[MAXARGS];
  int origc = tokenize(original, origv, MAXARGS);
  if(origc ==0){
    argv[0] = NULL;
    return 0;
  }

  if(expanded_flag && *expanded_flag){
    for(int i = 0; i < origc; i++)
      argv[i] = origv[i];
    argv[origc] = NULL;
    return origc;
  }

  int idx = find_aliases(origv[0]);
  if(idx < 0){
    for(int i = 0; i < origc; i++)
      argv[i] = origv[i];
    argv[origc] = NULL;
    return origc;
    
  }

  char *exp_copy = strdup(aliases[idx].expansion);
  if (!exp_copy){
    perror("strdup");
    argv[0] = NULL;
    return 0;
  }
  
  *to_free2 = exp_copy;

  char *expv[MAXARGS];
  int expc = tokenize(exp_copy, expv, MAXARGS);

  int outc = 0;
  for (int i = 0; i < expc && outc < maxargs - 1; i++) argv[outc++] = expv[i];
  for (int i = 1; i < origc && outc < maxargs - 1; i++) argv[outc++] = origv[i];
  argv[outc] = NULL;

  if (expanded_flag) *expanded_flag = 1;        // 라인당 1회 확장 사용
  return outc;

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
  if (nseg <= 0) return;

  int expanded_flag = 0;

  // holds[i][0] = strdup(seg[i]) 원본 버퍼
  // holds[i][1] = strdup(expansion) 확장 버퍼
  char *holds[3][2] = {{0}};
  char *argvs[3][MAXARGS];

  // 각 세그먼트 토큰화 및 1회 alias 확장
  for (int i = 0; i < nseg; i++){
    tokenize_alias(seg[i], argvs[i], MAXARGS, &expanded_flag, &holds[i][0], &holds[i][1]);
    if (!argvs[i][0]){
      fprintf(stderr, "empty command in pipeline\n");
      for (int k = 0; k <= i; k++){
        free(holds[k][0]); free(holds[k][1]);
      }
      return;
    }
  }

  // 파이프 없는 단일 세그먼트일 경우 바로 실행
  if (nseg == 1){
    pid_t pid = fork();
    if (pid == 0){
      execvp(argvs[0][0], argvs[0]);
      perror("execvp");
      _exit(127);
    } else if (pid < 0){
      perror("fork");
    } else {
      waitpid(pid, NULL, 0);
    }
    free(holds[0][0]); free(holds[0][1]);
    return;
  }

  // nseg == 2 or 3 에서 사용할 파이프 준비
  int p[2][2]; // 최대 2개 파이프
  for (int i = 0; i < nseg - 1; i++){
    if (pipe(p[i]) == -1){
      perror("pipe");
      // 이미 만든 파이프 정리
      for (int j = 0; j < i; j++){
        close(p[j][0]); close(p[j][1]);
      }
      for (int k = 0; k < nseg; k++){ free(holds[k][0]); free(holds[k][1]); }
      return;
    }
  }

  pid_t kids[3] = {-1,-1,-1};

  // 첫 번째 프로세스: stdout → p[0][1]
  kids[0] = fork();
  if (kids[0] == 0){
    if (dup2(p[0][1], STDOUT_FILENO) == -1){ perror("dup2"); _exit(127); }
    // 자식에서 모든 파이프 닫기
    close(p[0][0]); close(p[0][1]);
    if (nseg == 3){ close(p[1][0]); close(p[1][1]); }
    execvp(argvs[0][0], argvs[0]);
    perror("execvp");
    _exit(127);
  } else if (kids[0] < 0){
    perror("fork");
  }

  if (nseg == 2){
    // 두 번째 프로세스: stdin ← p[0][0]
    kids[1] = fork();
    if (kids[1] == 0){
      if (dup2(p[0][0], STDIN_FILENO) == -1){ perror("dup2"); _exit(127); }
      close(p[0][0]); close(p[0][1]);
      execvp(argvs[1][0], argvs[1]);
      perror("execvp");
      _exit(127);
    } else if (kids[1] < 0){
      perror("fork");
    }

    // 부모는 파이프 닫기
    close(p[0][0]); close(p[0][1]);

    // 자식 대기
    for (int i = 0; i < 2; i++){
      if (kids[i] > 0) waitpid(kids[i], NULL, 0);
    }

    // 메모리 해제
    for (int k = 0; k < 2; k++){ free(holds[k][0]); free(holds[k][1]); }
    return;
  }

  // nseg == 3
  // 두 번째 프로세스: stdin ← p[0][0], stdout → p[1][1]
  kids[1] = fork();
  if (kids[1] == 0){
    if (dup2(p[0][0], STDIN_FILENO) == -1){ perror("dup2"); _exit(127); }
    if (dup2(p[1][1], STDOUT_FILENO) == -1){ perror("dup2"); _exit(127); }
    // 자식에서 파이프 전부 닫기
    close(p[0][0]); close(p[0][1]);
    close(p[1][0]); close(p[1][1]);
    execvp(argvs[1][0], argvs[1]);
    perror("execvp");
    _exit(127);
  } else if (kids[1] < 0){
    perror("fork");
  }

  // 세 번째 프로세스: stdin ← p[1][0]
  kids[2] = fork();
  if (kids[2] == 0){
    if (dup2(p[1][0], STDIN_FILENO) == -1){ perror("dup2"); _exit(127); }
    // 자식에서 파이프 전부 닫기
    close(p[0][0]); close(p[0][1]);
    close(p[1][0]); close(p[1][1]);
    execvp(argvs[2][0], argvs[2]);
    perror("execvp");
    _exit(127);
  } else if (kids[2] < 0){
    perror("fork");
  }

  // 부모는 모든 파이프 닫기
  close(p[0][0]); close(p[0][1]);
  close(p[1][0]); close(p[1][1]);

  // 모든 자식 wait
  for (int i = 0; i < 3; i++){
    if (kids[i] > 0) waitpid(kids[i], NULL, 0);
  }

  // 메모리 해제
  for (int k = 0; k < 3; k++){
    free(holds[k][0]); free(holds[k][1]);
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

    if(definite_alias(line))
      continue;

    char *copy_for_pipe = strdup(line);
    if (!copy_for_pipe){ perror("strdup"); continue; }
    if (strstr(copy_for_pipe, " | ") != NULL){
      run_pipeline(copy_for_pipe);
      free(copy_for_pipe);
      continue;
    }
    free(copy_for_pipe);

    char *copy = strdup(line);
    char *argv[MAXARGS];
    int expanded_flag = 0;
    char *h1 = NULL, *h2 = NULL;            // tokenize_alias 가 넘겨줄 버퍼 포인터
    int argc = tokenize_alias(copy, argv, MAXARGS, &expanded_flag, &h1, &h2);
    if (argc == 0){
      free(copy);
      free(h1);
     free(h2);
     continue;
    }
	
    if (strcmp(argv[0], "cd") == 0) {
      if (argc == 2 && strcmp(argv[1], "~") == 0) {
          const char *target = getenv("HOME");
          if (!target) {
              target = "/";
          }
          if (chdir(target) < 0) {
              perror("cd");
          }
      }
      else if (argc == 2) {
          if (chdir(argv[1]) < 0) {
              perror("cd");
          }
      }
      else {
          fprintf(stderr, "cd: No such file or directory\n");
      }
      free(copy);
      free(h1);
      free(h2);
      continue;
    }

    if (strcmp(argv[0], "pwd") == 0 ||
     strcmp(argv[0], "cat") == 0 ||
     strcmp(argv[0], "ls")  == 0 ||
     strcmp(argv[0], "grep")== 0 ||
     strcmp(argv[0], "echo")== 0 ||
     strcmp(argv[0], "wc")  == 0){
      run_external(argv);
      free(copy);
      free(h1);
      free(h2);
       continue;
    }
  }
  free(line);
  return 0;
  
}
