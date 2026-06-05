bits 32

extern main
extern sys_exit

global _start

section .text

_start:
    ; Stack structure at entry:
    ; [esp]     = argc
    ; [esp + 4] = argv[0]
    ; ...
    ; [esp + 4*argc + 4] = NULL (end of argv)
    
    mov eax, [esp]      ; eax = argc
    lea ecx, [esp + 4]  ; ecx = argv (pointer to argv[0])
    
    ; Environment follows argv. It's an array of pointers ending with NULL.
    ; lea edx, [esp + 4*eax + 8] ; edx = envp
    
    push ecx            ; argv
    push eax            ; argc
    
    call main
    add esp, 8

    push eax       ; Status code from main
    call sys_exit