OUTPUT_FORMAT("elf64-x86-64")
OUTPUT_ARCH("i386:x86-64")
ENTRY(__k_unpaged_MINIX)

_kern_phys_base = 0x00400000;	/* phys 4MB aligned for convenient remapping */
_kern_vir_base =  0xFFFFFFFF80400000;	/* kernel image lives in the top 2GB */
_kern_offset = (_kern_vir_base - _kern_phys_base);

__k_unpaged__kern_offset = _kern_offset;
__k_unpaged__kern_vir_base = _kern_vir_base;
__k_unpaged__kern_phys_base = _kern_phys_base;

SECTIONS
{
	. = _kern_phys_base;
	__k_unpaged__kern_unpaged_start = .;

	.unpaged_text : { unpaged_*.o(.text) }
	.unpaged_data ALIGN(4096) : { unpaged_*.o(.data .rodata* .smap_*) }
	.unpaged_bss  ALIGN(4096) : { unpaged_*.o(.bss COMMON) }
	__k_unpaged__kern_unpaged_end = .;

	. += _kern_offset;

	/* The text shares no 2MB page with anything that the running kernel
	 * writes to: it is mapped read-only, everything after it as
	 * non-executable (pg_mapkernel()). */
	.text ALIGN(4096) : AT(ADDR(.text) - _kern_offset) { *(.text*) }
	. = ALIGN(0x200000);
	__k_unpaged__kern_text_size = . - _kern_vir_base;
	_kern_text_size = __k_unpaged__kern_text_size;

	usermapped_start = .;
	.usermapped_glo : AT(ADDR(.usermapped_glo) - _kern_offset) { *(.usermapped_glo) }
	. = ALIGN(4096); usermapped_nonglo_start = .;
	.usermapped : AT(ADDR(.usermapped) - _kern_offset) { *(.usermapped) }
	. = ALIGN(4096); usermapped_end = .;
	.data ALIGN(4096) : AT(ADDR(.data) - _kern_offset) { *(.data .rodata* )
		/* where STAC and CLAC go, see sconst.h */
		. = ALIGN(8);
		smap_stac_start = .; *(.smap_stac) smap_stac_end = .;
		smap_clac_start = .; *(.smap_clac) smap_clac_end = .;
	}
	. = ALIGN(4096);
	.bss ALIGN(4096)  : AT(ADDR(.bss) - _kern_offset) { *(.bss* COMMON)
		__k_unpaged__kern_size = . - _kern_vir_base;
		_kern_size = __k_unpaged__kern_size;
	}
	_end = .;

	/DISCARD/ : { *(.eh_frame) *(.eh_frame_hdr) *(.note*) *(.comment) }
}
