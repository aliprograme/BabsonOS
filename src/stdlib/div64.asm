[bits 32]
global x86_div64_32

section .text
x86_div64_32:
    push ebp
    mov ebp, esp
    push ebx

    ; Load dividend (64-bit) into edx:eax
    mov eax, [ebp + 8]   ; Low
    mov edx, [ebp + 12]  ; High
    
    ; Load divisor
    mov ecx, [ebp + 16]
    
    ; Perform division
    div ecx
    
    ; Store quotient
    mov ebx, [ebp + 20]
    mov [ebx], eax
    mov dword [ebx + 4], 0 ; Since div 32-bit only produces 32-bit quotient
    
    ; Store remainder
    mov ebx, [ebp + 24]
    mov [ebx], edx
    
    pop ebx
    mov esp, ebp
    pop ebp
    ret