/* The first 0x90 bytes of the game file: the room of the NRO header, which elf2nro fills in, and GameFileStart (game_file.h) */
    .section .crt0, "ax"
    .global _start
    .hidden _start
_start:
    ret
    .word 0
    .space 0x80 - 8
    .ascii "GAME2OWG"
    .word _DYNAMIC - _start
    .word gow3_game_info - _start
