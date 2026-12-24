/* The certificates https.c trusts: Mozilla's list (third_party/cacert.pem, MPL-2.0), with the 0 at the end Mbed TLS wants */
    .section .rodata.gow3_cacert, "a"
    .global gow3_cacert, gow3_cacert_end
gow3_cacert:
    .incbin "../../third_party/cacert.pem"
    .byte 0
gow3_cacert_end:
