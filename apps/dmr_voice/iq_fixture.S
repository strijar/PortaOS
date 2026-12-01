.section .rodata.dmr_iq,"a",%progbits
.balign 4
.global dmr_iq_fixture
.type dmr_iq_fixture, %object
dmr_iq_fixture:
.incbin "apps/dmr_voice/iq_fixture.iq16"
.size dmr_iq_fixture, .-dmr_iq_fixture
