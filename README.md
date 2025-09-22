# MiniShell

운영체제 수업 과제용 미니 쉘 구현 프로젝트입니다.  
기본적인 쉘 기능과 일부 명령어(`cd`, `ls`)를 직접 구현했습니다.

---

## Features

- `quit` : 프로그램 종료
- `cd ~` : 홈 디렉토리로 이동
- `ls` : 현재 디렉토리 파일 목록 출력
- `ls -a` : 숨김 파일 포함 출력
- `ls -l` : 파일 상세 정보 출력 (권한, 링크 수, 사용자, 그룹, 크기, 수정 시각)
- `ls -al` : `-a` + `-l` 동시 적용
- 외부 명령 실행 지원 (`ls`, `cat`, `echo` 등 시스템의 execvp 사용)

---

## Build & Run

```bash
# 컴파일
gcc -o minishell main.c

# 실행
./minishell
