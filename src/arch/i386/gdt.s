section .text
global gdt_flush

gdt_flush:
    mov eax, [esp + 4]
    lgdt [eax]

    mov ax, 0x10      ; data segment offset fr
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    jmp 0x08:.flush   ; code segment far jump; ts is required idc
.flush:
    ret

; no executable stack, keeps ld quiet on modern binutils
section .note.GNU-stack noalloc noexec nowrite progbits
