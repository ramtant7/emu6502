#pragma once

#include <stdint.h>
#include "memory.h"

#define MAX_RAM 64

struct state {
	uint32_t pc, s, a, x, y, p, n;
	uint32_t addr[MAX_RAM], val[MAX_RAM];
};

class Cpu {
public:
	Cpu(Memory *mem);
	void reset();
	int step();

	void load(const struct state* st);
	int compare(const struct state* want, uint32_t want_cycles, int cycles);

private:
	uint16_t pc;
	uint8_t a, x, y, sp, p;
	uint64_t cycles;
	Memory* mem;


	uint16_t read16(uint16_t addr);
	int execute(uint8_t op);
	int check(const char* name, uint32_t want, uint32_t got);
	void set_flag(uint8_t flag, int on);
	uint8_t set_nz(uint8_t v);
	uint16_t read16_in_page(uint16_t addr);
	uint8_t fetch();
	uint16_t fetch16();
	uint16_t indexed(uint16_t base, uint8_t index, int* crossed);
	int32_t sign_extend(int32_t v);
	void adc_binary(uint8_t m);
	void adc(uint8_t m);
	void sbc(uint8_t m);
	uint8_t asl(uint8_t v);
	uint8_t lsr(uint8_t v);
	uint8_t rol(uint8_t v);
	uint8_t ror(uint8_t v);
	void compare(uint8_t reg, uint8_t v);
	uint16_t branch(int taken);
	void bit(uint8_t v);

	void inx();
	void iny();
	void dex();
	void dey();

	uint8_t pull();
	uint16_t pull16();
	void push(uint8_t v);
	void push16(uint16_t v);
	void push_a();
	void pull_a();
	void push_p();
	void pull_p();

	void and_imm();
	void and_abs();
	void and_zp();
	void and_zpx();
	void and_izx();
	int and_izy();
	int and_abx();
	int and_aby();

	void or_imm();
	void or_abs();
	void or_zp();
	void or_zpx();
	void or_izx();
	int or_izy();
	int or_abx();
	int or_aby();

	void xor_imm();
	void xor_abs();
	void xor_zp();
	void xor_zpx();
	void xor_izx();
	int xor_izy();
	int xor_abx();
	int xor_aby();

	void lda_imm();
	void lda_abs();
	void lda_zp();
	void lda_zpx();
	void lda_izx();
	int lda_izy();
	int lda_abx();
	int lda_aby();

	void ldx_imm();
	void ldx_abs();
	void ldx_zp();
	void ldx_zpy();
	int ldx_aby();

	void ldy_imm();
	void ldy_abs();
	void ldy_zp();
	void ldy_zpx();
	int ldy_abx();

	void sta_abs();
	void sta_zp();
	void sta_zpx();
	void sta_izx();
	void sta_izy();
	void sta_abx();
	void sta_aby();

	void stx_abs();
	void stx_zp();
	void stx_zpy();

	void sty_abs();
	void sty_zp();
	void sty_zpx();

	void tax();
	void tay();
	void tsx();
	void txa();
	void txs();
	void tya();

	void adc_imm();
	void adc_abs();
	void adc_zp();
	void adc_zpx();
	void adc_izx();
	int adc_izy();
	int adc_abx();
	int adc_aby();

	void asl_abs();
	void asl_zp();
	void asl_zpx();
	void asl_a();
	void asl_abx();

	void lsr_abs();
	void lsr_zp();
	void lsr_zpx();
	void lsr_a();
	void lsr_abx();

	void rol_abs();
	void rol_zp();
	void rol_zpx();
	void rol_a();
	void rol_abx();

	void ror_abs();
	void ror_zp();
	void ror_zpx();
	void ror_a();
	void ror_abx();

	void jmp_abs();
	void jmp_ind();
	void jsr();

	void rti();
	void rts();

	void cmp_imm();
	void cmp_abs();
	void cmp_zp();
	void cmp_zpx();
	void cmp_izx();
	int cmp_izy();
	int cmp_abx();
	int cmp_aby();

	void cpx_imm();
	void cpx_abs();
	void cpx_zp();

	void cpy_imm();
	void cpy_abs();
	void cpy_zp();

	void sbc_imm();
	void sbc_abs();
	void sbc_zp();
	void sbc_zpx();
	void sbc_izx();
	int sbc_izy();
	int sbc_abx();
	int sbc_aby();

	void inc_abs();
	void inc_zp();
	void inc_zpx();
	void inc_abx();

	void dec_abs();
	void dec_zp();
	void dec_zpx();
	void dec_abx();

	int bcc();
	int bcs();
	int beq();
	int bne();
	int bmi();
	int bpl();
	int bvc();
	int bvs();

	void bit_abs();
	void bit_zp();

	void brk();
};