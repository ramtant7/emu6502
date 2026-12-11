#include <stdio.h>

#include "cpu.h"
#include "memory.h"

enum {
	FLAG_C = 0x01, //Carry                  вылез за границы байта
	FLAG_Z = 0x02, //Zero result
	FLAG_I = 0x04, //Interrupt disable
	FLAG_D = 0x08, //Decimal mode
	FLAG_B = 0x10, //Break command
	FLAG_U = 0x20, //дополнительный регистр
	FLAG_V = 0x40, //Overflow               вылез за знаковую границу байта
	FLAG_N = 0x80, //Negative result
};


Cpu::Cpu(Memory* mem) {
	this->mem = mem;
}


//                                          PUBLIC FUNCTIONS
void Cpu::reset() {
	a = 0;
	x = 0;
	y = 0;
	p = 0xFD;
	pc = read16(0xFFFC);
	cycles = 7;
}

int Cpu::step() {
	uint16_t start = pc;
	int n = execute(mem->read(pc++));

	if (n < 0) {
		pc = start;
		return -1;
	}
	cycles += (uint64_t)n;
	return n;
}

void Cpu::load(const struct state* st)
{
	pc = (uint16_t)st->pc;
	sp = (uint8_t)st->s;
	a = (uint8_t)st->a;
	x = (uint8_t)st->x;
	y = (uint8_t)st->y;
	p = (uint8_t)st->p;
	cycles = 0;
	for (uint32_t i = 0; i < st->n; i++)
		mem->write((uint16_t)st->addr[i], (uint8_t)st->val[i]);
}

int Cpu::compare(const struct state *want, uint32_t want_cycles, int cycles)
{
	int bad = 0;

	bad += check("PC", want->pc, pc);
	bad += check("SP", want->s, sp);
	bad += check("A", want->a, a);
	bad += check("X", want->x, x);
	bad += check("Y", want->y, y);
	bad += check("P", want->p, p);
	bad += check("cycles", want_cycles, (unsigned)cycles);
	for (unsigned i = 0; i < want->n; i++) {
		char name[16];
		snprintf(name, sizeof name, "[$%04X]", want->addr[i]);
		bad += check(name, want->val[i], mem->read((uint16_t)want->addr[i]));
	}
	return bad;
}



//                                          PRIVATE FUNCTIONS


void Cpu::set_flag(uint8_t flag, int on)
{
	if (on == 0) {                        //  (on ? flag : 0) если верно то первое иначе второе
		p = (uint8_t)((p & ~flag) | 0);
	}
	else
	{
		p = (uint8_t)((p & ~flag) | flag);
	}
}

uint8_t Cpu::set_nz(uint8_t v) {
	p = (uint8_t)((p & ~(FLAG_N | FLAG_Z)) | (v & FLAG_N) | (v ? 0 : FLAG_Z)); //(биты флагов N и Z сбросятся до 0) (смотрит на старший бит числа)
	return v;
}

void Cpu::inx() {
	x = set_nz((uint8_t)(x + 1));
}

void Cpu::iny() {
	y = set_nz((uint8_t)(y + 1));
}

void Cpu::dex() {
	x = set_nz((uint8_t)(x - 1));
}

void Cpu::dey() {
	y = set_nz((uint8_t)(y - 1));
}

uint16_t Cpu::read16_in_page(uint16_t addr)
{
	uint16_t hi = (uint16_t)((addr & 0xFF00) | ((addr + 1) & 0xFF));
	return (uint16_t)(mem->read(addr) | mem->read(hi) << 8);
}

uint8_t Cpu::fetch()
{
	return mem->read(pc++);
}

uint16_t Cpu::fetch16()
{
	uint8_t lo = fetch();
	return (uint16_t)(lo | fetch() << 8);
}

uint16_t Cpu::indexed(uint16_t base, uint8_t index, int* crossed)
{
	uint16_t addr = (uint16_t)(base + index);
	*crossed = (base ^ addr) > 0xFF;
	return addr;
}

int32_t Cpu::sign_extend(int32_t v)
{
	if (v >= 0x80) { return v - 0x100; }
	else { return v; }
}

void Cpu::adc_binary(uint8_t m)
{
	uint32_t sum = a + m + (p & FLAG_C);
	set_flag(FLAG_C, sum > 0xFF);
	set_flag(FLAG_V, ~(a ^ m) & (a ^ sum) & 0x80); // рассматривает 4 случая сложения двух знаковых чисел от -127 до 127
	a = set_nz((uint8_t)sum);
}

void Cpu::adc(uint8_t m)
{
	if (!(p & FLAG_D))
	{
		adc_binary(m); // выполняем если двоичный режим
	}
	else // выполняем если десятичный режим
	{
		int32_t carry = p & FLAG_C;
		int32_t lo = (a & 0x0F) + (m & 0x0F) + carry;
		if (lo >= 0x0A) { lo = ((lo + 0x06) & 0x0F) + 0x10; }
		int32_t sum = (a & 0xF0) + (m & 0xF0) + lo;
		if (sum >= 0xA0) { sum = sum + 0x60; }

		int32_t signed_sum = sign_extend(a & 0xF0) + sign_extend(m & 0xF0) + lo;

		set_flag(FLAG_Z, !(uint8_t)(a + m + carry));
		set_flag(FLAG_N, (uint32_t)signed_sum & 0x80);
		set_flag(FLAG_V, signed_sum < -128 || signed_sum > 127);
		set_flag(FLAG_C, sum >= 0x100);

		a = (uint8_t)sum;

	}
}

void Cpu::sbc(uint8_t m)
{


	if (!(p & FLAG_D)) 
	{  
		adc_binary((uint8_t)~m);
	}
	else
	{

		int lo = (a & 0x0F) - (m & 0x0F) - !(p & FLAG_C);
		if (lo < 0)
		{
			lo = (int)((unsigned)(lo - 0x06) & 0x0Fu) - 0x10;
		}
		int r = (a & 0xF0) - (m & 0xF0) + lo;
		if (r < 0) { r = r - 0x60; }

		uint32_t sum = a + (uint8_t)~m + (p & FLAG_C);

		set_flag(FLAG_Z, !(uint8_t)(sum & 0xFF));
		set_flag(FLAG_N, (uint8_t)(sum & 0x80));
		//set_nz((uint8_t)sum);
		set_flag(FLAG_C, sum > 0xFF);
		set_flag(FLAG_V, ~(a ^ ~m) & (a ^ sum) & 0x80);

		a = (uint8_t)r;
	}
}


uint8_t Cpu::asl(uint8_t v)
{
	set_flag(FLAG_C, v & 0x80);
	return set_nz((uint8_t)(v << 1));
}

uint8_t Cpu::lsr(uint8_t v)
{
	set_flag(FLAG_C, v & 0x01);
	return set_nz((uint8_t)(v >> 1));
}

uint8_t Cpu::rol(uint8_t v)
{
	int in = p & FLAG_C;
	set_flag(FLAG_C, v & 0x80);
	return set_nz((uint8_t)(v << 1 | in));
}

uint8_t Cpu::ror(uint8_t v)
{
	int in = p & FLAG_C;
	set_flag(FLAG_C, v & 0x01);
	return set_nz((uint8_t)(v >> 1 | in << 7));
}

void Cpu::compare(uint8_t reg, uint8_t v)
{
	set_flag(FLAG_C, reg >= v);
	set_nz((uint8_t)(reg - v));
}

uint16_t Cpu::branch(int taken)
{
	uint8_t off = fetch();
	uint16_t target;

	if (!taken) { return 2; }

	if (off & 0x80){
		target = (uint16_t)(pc + off - 0x100);
	}
	else{
		target = (uint16_t)(pc + off);
	}

	int crossed = (target ^ pc) > 0xFF;
	pc = target;
	return 3 + crossed;
}

void Cpu::bit(uint8_t v)
{
	if (a & v){
		p = (uint8_t)((p & ~(FLAG_N | FLAG_V | FLAG_Z)) | (v & (FLAG_N | FLAG_V)));
	}
	else{
		p = (uint8_t)((p & ~(FLAG_N | FLAG_V | FLAG_Z)) | (v & (FLAG_N | FLAG_V)) | FLAG_Z);
	}
}

void Cpu::push(uint8_t v)
{
	mem->write((uint16_t)(0x100 | sp--), v);
}

void Cpu::push16(uint16_t v)
{
	push((uint8_t)(v >> 8));
	push((uint8_t)v);
}

uint8_t Cpu::pull()
{
	return mem->read((uint16_t)(0x100 | ++sp));
}

uint16_t Cpu::pull16()
{
	uint8_t lo = pull();
	return (uint16_t)(lo | pull() << 8);
}

void Cpu::push_a() 
{
	push(a);
}

void Cpu::pull_a() 
{
	a = set_nz(pull());
}

void Cpu::push_p()
{
	push(p | FLAG_B | FLAG_U);
}

void Cpu::pull_p()
{
	p = (uint8_t)((pull() & ~FLAG_B) | FLAG_U);
}

// AND

void Cpu::and_imm() 
{
	a = set_nz(a & fetch());
}

void Cpu::and_abs() 
{
	a = set_nz(a & mem->read(fetch16()));
}

void Cpu::and_zp() 
{
	a = set_nz(a & mem->read(fetch()));
}

void Cpu::and_zpx() 
{
	uint16_t addr = (uint8_t)(fetch() + x);

	a = set_nz(a & mem->read(addr));
}

void Cpu::and_izx()
{
	uint16_t addr = read16_in_page((uint8_t)(fetch() + x));

	a = set_nz(a & mem->read(addr));
}

int Cpu::and_izy()
{
	int crossed;

	uint16_t addr = indexed(read16_in_page(fetch()), y, &crossed);

	a = set_nz(a & mem->read(addr));

	return crossed;
}

int Cpu::and_abx()
{
	int crossed;

	uint16_t addr = indexed(fetch16(), x, &crossed);

	a = set_nz(a & mem->read(addr));

	return crossed;
}

int Cpu::and_aby()
{
	int crossed;

	uint16_t addr = indexed(fetch16(), y, &crossed);

	a = set_nz(a & mem->read(addr));

	return crossed;
}

// OR

void Cpu::or_imm()
{
	a = set_nz(a | fetch());
}

void Cpu::or_abs()
{
	a = set_nz(a | mem->read(fetch16()));
}

void Cpu::or_zp()
{
	a = set_nz(a | mem->read(fetch()));
}

void Cpu::or_zpx()
{
	uint16_t addr = (uint8_t)(fetch() + x);

	a = set_nz(a | mem->read(addr));
}

void Cpu::or_izx()
{
	uint16_t addr = read16_in_page((uint8_t)(fetch() + x));

	a = set_nz(a | mem->read(addr));
}

int Cpu::or_izy()
{
	int crossed;

	uint16_t addr = indexed(read16_in_page(fetch()), y, &crossed);

	a = set_nz(a | mem->read(addr));

	return crossed;
}

int Cpu::or_abx()
{
	int crossed;

	uint16_t addr = indexed(fetch16(), x, &crossed);

	a = set_nz(a | mem->read(addr));

	return crossed;
}

int Cpu::or_aby()
{
	int crossed;

	uint16_t addr = indexed(fetch16(), y, &crossed);

	a = set_nz(a | mem->read(addr));

	return crossed;
}

// XOR

void Cpu::xor_imm()
{
	a = set_nz(a ^ fetch());
}

void Cpu::xor_abs()
{
	a = set_nz(a ^ mem->read(fetch16()));
}

void Cpu::xor_zp()
{
	a = set_nz(a ^ mem->read(fetch()));
}

void Cpu::xor_zpx()
{
	uint16_t addr = (uint8_t)(fetch() + x);

	a = set_nz(a ^ mem->read(addr));
}

void Cpu::xor_izx()
{
	uint16_t addr = read16_in_page((uint8_t)(fetch() + x));

	a = set_nz(a ^ mem->read(addr));
}

int Cpu::xor_izy()
{
	int crossed;

	uint16_t addr = indexed(read16_in_page(fetch()), y, &crossed);

	a = set_nz(a ^ mem->read(addr));

	return crossed;
}

int Cpu::xor_abx()
{
	int crossed;

	uint16_t addr = indexed(fetch16(), x, &crossed);

	a = set_nz(a ^ mem->read(addr));

	return crossed;
}

int Cpu::xor_aby()
{
	int crossed;

	uint16_t addr = indexed(fetch16(), y, &crossed);

	a = set_nz(a ^ mem->read(addr));

	return crossed;
}

// LDA

void Cpu::lda_imm()
{
	a = set_nz(fetch());
}

void Cpu::lda_abs()
{
	a = set_nz(mem->read(fetch16()));
}

void Cpu::lda_zp()
{
	a = set_nz(mem->read(fetch()));
}

void Cpu::lda_zpx()
{
	uint16_t addr = (uint8_t)(fetch() + x);

	a = set_nz(mem->read(addr));
}

void Cpu::lda_izx()
{
	uint16_t addr = read16_in_page((uint8_t)(fetch() + x));

	a = set_nz(mem->read(addr));
}

int Cpu::lda_izy()
{
	int crossed;

	uint16_t addr = indexed(read16_in_page(fetch()), y, &crossed);

	a = set_nz(mem->read(addr));

	return crossed;
}

int Cpu::lda_abx()
{
	int crossed;

	uint16_t addr = indexed(fetch16(), x, &crossed);

	a = set_nz(mem->read(addr));

	return crossed;
}

int Cpu::lda_aby()
{
	int crossed;

	uint16_t addr = indexed(fetch16(), y, &crossed);

	a = set_nz(mem->read(addr));

	return crossed;
}

// LDX

void Cpu::ldx_imm()
{
	x = set_nz(fetch());
}

void Cpu::ldx_abs()
{
	x = set_nz(mem->read(fetch16()));
}

void Cpu::ldx_zp()
{
	x = set_nz(mem->read(fetch()));
}

void Cpu::ldx_zpy()
{
	uint16_t addr = (uint8_t)(fetch() + y);

	x = set_nz(mem->read(addr));
}

int Cpu::ldx_aby()
{
	int crossed;

	uint16_t addr = indexed(fetch16(), y, &crossed);

	x = set_nz(mem->read(addr));

	return crossed;
}

// LDY

void Cpu::ldy_imm()
{
	y = set_nz(fetch());
}

void Cpu::ldy_abs()
{
	y = set_nz(mem->read(fetch16()));
}

void Cpu::ldy_zp()
{
	y = set_nz(mem->read(fetch()));
}

void Cpu::ldy_zpx()
{
	uint16_t addr = (uint8_t)(fetch() + x);

	y = set_nz(mem->read(addr));
}

int Cpu::ldy_abx()
{
	int crossed;

	uint16_t addr = indexed(fetch16(), x, &crossed);

	y = set_nz(mem->read(addr));

	return crossed;
}

// STA

void Cpu::sta_abs()
{
	mem->write(fetch16(), a);
}

void Cpu::sta_zp()
{
	mem->write(fetch(), a);
}

void Cpu::sta_zpx()
{
	mem->write((uint8_t)(fetch() + x), a);
}

void Cpu::sta_izx()
{
	mem->write(read16_in_page((uint8_t)(fetch() + x)), a);
}

void Cpu::sta_izy()
{
	int crossed;

	uint16_t addr = indexed(read16_in_page(fetch()), y, &crossed);

	mem->write(addr, a);
}

void Cpu::sta_abx()
{
	int crossed;

	uint16_t addr = indexed(fetch16(), x, &  crossed);

	mem->write(addr, a);
}

void Cpu::sta_aby()
{
	int crossed;

	uint16_t addr = indexed(fetch16(), y, &crossed);

	mem->write(addr, a);
}

// STX

void Cpu::stx_abs()
{
	mem->write(fetch16(), x);
}

void Cpu::stx_zp()
{
	mem->write(fetch(), x);
}

void Cpu::stx_zpy()
{
	mem->write((uint8_t)(fetch() + y), x);
}

// STY

void Cpu::sty_abs()
{
	mem->write(fetch16(), y);
}

void Cpu::sty_zp()
{
	mem->write(fetch(), y);
}

void Cpu::sty_zpx()
{
	mem->write((uint8_t)(fetch() + x), y);
}

// TRANSFER

void Cpu::tax()
{
	x = set_nz(a);
}

void Cpu::tay()
{
	y = set_nz(a);
}

void Cpu::tsx()
{
	x = set_nz(sp);
}

void Cpu::txa()
{
	a = set_nz(x);
}

void Cpu::txs()
{
	sp = x;
}

void Cpu::tya()
{
	a = set_nz(y);
}

// ADC

void Cpu::adc_imm()
{
	uint8_t m = fetch();
	adc(m);
}

void Cpu::adc_abs()
{
	uint8_t m = mem->read(fetch16());
	adc(m);
}

void Cpu::adc_zp()
{
	uint8_t m = mem->read(fetch());
	adc(m);
}

void Cpu::adc_zpx()
{
	uint16_t addr = (uint8_t)(fetch() + x);
	uint8_t m = mem->read(addr);
	adc(m);
}

void Cpu::adc_izx()
{
	uint16_t addr = read16_in_page((uint8_t)(fetch() + x));
	uint8_t m = mem->read(addr);
	adc(m);
}

int Cpu::adc_izy()
{
	int crossed;
	uint16_t addr = indexed(read16_in_page(fetch()), y, &crossed);
	uint8_t m = mem->read(addr);
	adc(m);
	return crossed;
}

int Cpu::adc_abx()
{
	int crossed;
	uint16_t addr = indexed(fetch16(), x, &crossed);
	uint8_t m = mem->read(addr);
	adc(m);
	return crossed;
}

int Cpu::adc_aby()
{
	int crossed;
	uint16_t addr = indexed(fetch16(), y, &crossed);
	uint8_t m = mem->read(addr);
	adc(m);
	return crossed;
}

// ASL

void Cpu::asl_abs()
{
	uint16_t addr = fetch16();
	uint8_t value = mem->read(addr);
	uint8_t result = asl(value);
	mem->write(addr, result);
}

void Cpu::asl_zp()
{
	uint16_t addr = fetch();
	uint8_t value = mem->read(addr);
	uint8_t result = asl(value);
	mem->write(addr, result);
}

void Cpu::asl_zpx()
{
	uint16_t addr = (uint8_t)(fetch() + x);
	uint8_t value = mem->read(addr);
	uint8_t result = asl(value);
	mem->write(addr, result);
}

void Cpu::asl_a()
{
	a = asl(a);
}

void Cpu::asl_abx()
{
	uint16_t addr = fetch16() + x;
	uint8_t value = mem->read(addr);
	uint8_t result = asl(value);
	mem->write(addr, result);
}

// LSR

void Cpu::lsr_abs()
{
	uint16_t addr = fetch16();
	uint8_t value = mem->read(addr);
	uint8_t result = lsr(value);
	mem->write(addr, result);
}

void Cpu::lsr_zp()
{
	uint16_t addr = fetch();
	uint8_t value = mem->read(addr);
	uint8_t result = lsr(value);
	mem->write(addr, result);
}

void Cpu::lsr_zpx()
{
	uint16_t addr = (uint8_t)(fetch() + x);
	uint8_t value = mem->read(addr);
	uint8_t result = lsr(value);
	mem->write(addr, result);
}

void Cpu::lsr_a()
{
	a = lsr(a);
}

void Cpu::lsr_abx()
{
	uint16_t addr = fetch16() + x;
	uint8_t value = mem->read(addr);
	uint8_t result = lsr(value);
	mem->write(addr, result);
}

// ROL

void Cpu::rol_abs()
{
	uint16_t addr = fetch16();
	uint8_t value = mem->read(addr);
	uint8_t result = rol(value);
	mem->write(addr, result);
}

void Cpu::rol_zp()
{
	uint16_t addr = fetch();
	uint8_t value = mem->read(addr);
	uint8_t result = rol(value);
	mem->write(addr, result);
}

void Cpu::rol_zpx()
{
	uint16_t addr = (uint8_t)(fetch() + x);
	uint8_t value = mem->read(addr);
	uint8_t result = rol(value);
	mem->write(addr, result);
}

void Cpu::rol_a()
{
	a = rol(a);
}

void Cpu::rol_abx()
{
	uint16_t addr = fetch16() + x;
	uint8_t value = mem->read(addr);
	uint8_t result = rol(value);
	mem->write(addr, result);
}

// ROR

void Cpu::ror_abs()
{
	uint16_t addr = fetch16();
	uint8_t value = mem->read(addr);
	uint8_t result = ror(value);
	mem->write(addr, result);
}

void Cpu::ror_zp()
{
	uint16_t addr = fetch();
	uint8_t value = mem->read(addr);
	uint8_t result = ror(value);
	mem->write(addr, result);
}

void Cpu::ror_zpx()
{
	uint16_t addr = (uint8_t)(fetch() + x);
	uint8_t value = mem->read(addr);
	uint8_t result = ror(value);
	mem->write(addr, result);
}

void Cpu::ror_a()
{
	a = ror(a);
}

void Cpu::ror_abx()
{
	uint16_t addr = fetch16() + x;
	uint8_t value = mem->read(addr);
	uint8_t result = ror(value);
	mem->write(addr, result);
}

// Jump to location/subroutine

void Cpu::jmp_abs()
{
	pc = fetch16();
}

void Cpu::jmp_ind()
{
	pc = read16_in_page(fetch16());
}

void Cpu::jsr()
{
	uint8_t lo = fetch();
	push16(pc);
	pc = (uint16_t)(lo | mem->read(pc) << 8);
}

// Return from interrupt/subroutine

void Cpu::rti()
{
	pull_p();
	pc = pull16();
}

void Cpu::rts()
{
	pc = (uint16_t)(pull16() + 1);
}

// CMP 

void Cpu::cmp_imm()
{
	uint8_t v = fetch();
	compare(a, v);
}

void Cpu::cmp_abs()
{
	uint16_t addr = fetch16();
	compare(a, mem->read(addr));
}

void Cpu::cmp_zp()
{
	uint16_t addr = fetch();
	compare(a, mem->read(addr));
}

void Cpu::cmp_zpx()
{
	uint16_t addr = (uint8_t)(fetch() + x);
	compare(a, mem->read(addr));
}

void Cpu::cmp_izx()
{
	uint16_t addr = read16_in_page((uint8_t)(fetch() + x));
	compare(a, mem->read(addr));
}

int Cpu::cmp_izy()
{
	int crossed;
	uint16_t addr = indexed(read16_in_page(fetch()), y, &crossed);
	compare(a, mem->read(addr));
	return(crossed);
}

int Cpu::cmp_abx()
{
	int crossed;
	uint16_t addr = indexed(fetch16(), x, &crossed);
	compare(a, mem->read(addr));
	return(crossed);
}

int Cpu::cmp_aby()
{
	int crossed;
	uint16_t addr = indexed(fetch16(), y, &crossed);
	compare(a, mem->read(addr));
	return(crossed);
}

// CPX

void Cpu::cpx_imm()
{
	uint8_t v = fetch();
	compare(x, v);
}

void Cpu::cpx_abs()
{
	uint16_t addr = fetch16();
	compare(x, mem->read(addr));
}

void Cpu::cpx_zp()
{
	uint16_t addr = fetch();
	compare(x, mem->read(addr));
}

// CPY

void Cpu::cpy_imm()
{
	uint8_t v = fetch();
	compare(y, v);
}

void Cpu::cpy_abs()
{
	uint16_t addr = fetch16();
	compare(y, mem->read(addr));
}

void Cpu::cpy_zp()
{
	uint16_t addr = fetch();
	compare(y, mem->read(addr));
}

// SBC

void Cpu::sbc_imm()
{
	uint8_t m = fetch();
	sbc(m);
}

void Cpu::sbc_abs()
{
	uint8_t m = mem->read(fetch16());
	sbc(m);
}

void Cpu::sbc_zp()
{
	uint8_t m = mem->read(fetch());
	sbc(m);
}

void Cpu::sbc_zpx()
{
	uint16_t addr = (uint8_t)(fetch() + x);
	uint8_t m = mem->read(addr);
	sbc(m);
}

void Cpu::sbc_izx()
{
	uint16_t addr = read16_in_page((uint8_t)(fetch() + x));
	uint8_t m = mem->read(addr);
	sbc(m);
}

int Cpu::sbc_izy()
{
	int crossed;
	uint16_t addr = indexed(read16_in_page(fetch()), y, &crossed);
	uint8_t m = mem->read(addr);
	sbc(m);
	return crossed;
}

int Cpu::sbc_abx()
{
	int crossed;
	uint16_t addr = indexed(fetch16(), x, &crossed);
	uint8_t m = mem->read(addr);
	sbc(m);
	return crossed;
}

int Cpu::sbc_aby()
{
	int crossed;
	uint16_t addr = indexed(fetch16(), y, &crossed);
	uint8_t m = mem->read(addr);
	sbc(m);
	return crossed;
}

// INC

void Cpu::inc_abs()
{
	uint16_t addr = fetch16();
	uint8_t v = mem->read(addr);
	mem->write(addr, set_nz((uint8_t)(v + 1)));
}

void Cpu::inc_zp()
{
	uint16_t addr = fetch();
	uint8_t v = mem->read(addr);
	mem->write(addr, set_nz((uint8_t)(v + 1)));
}

void Cpu::inc_zpx()
{
	uint16_t addr = (uint8_t)(fetch() + x);
	uint8_t v = mem->read(addr);
	mem->write(addr, set_nz((uint8_t)(v + 1)));
}

void Cpu::inc_abx()
{
	int crossed;
	uint16_t addr = indexed(fetch16(), x, &crossed);
	uint8_t v = mem->read(addr);
	mem->write(addr, set_nz((uint8_t)(v + 1)));
}

// DEC

void Cpu::dec_abs()
{
	uint16_t addr = fetch16();
	uint8_t v = mem->read(addr);
	mem->write(addr, set_nz((uint8_t)(v - 1)));
}

void Cpu::dec_zp()
{
	uint16_t addr = fetch();
	uint8_t v = mem->read(addr);
	mem->write(addr, set_nz((uint8_t)(v - 1)));
}

void Cpu::dec_zpx()
{
	uint16_t addr = (uint8_t)(fetch() + x);
	uint8_t v = mem->read(addr);
	mem->write(addr, set_nz((uint8_t)(v - 1)));
}

void Cpu::dec_abx()
{
	int crossed;
	uint16_t addr = indexed(fetch16(), x, &crossed);
	uint8_t v = mem->read(addr);
	mem->write(addr, set_nz((uint8_t)(v - 1)));
}

// BRANCH WITH CONDITION

int Cpu::bcc()
{
	return branch(!(p & FLAG_C));
}

int Cpu::bcs()
{
	return branch(p & FLAG_C);
}

int Cpu::beq()
{
	return branch(p & FLAG_Z);
}

int Cpu::bne()
{
	return branch(!(p & FLAG_Z));
}

int Cpu::bmi()
{
	return branch(p & FLAG_N);
}

int Cpu::bpl()
{
	return branch(!(p & FLAG_N));
}

int Cpu::bvc()
{
	return branch(!(p & FLAG_V));
}

int Cpu::bvs()
{
	return branch(p & FLAG_V);
}

// BIT

void Cpu::bit_abs()
{
	uint16_t addr = fetch16();
	uint8_t v = mem->read(addr);
	bit(v);
}

void Cpu::bit_zp()
{
	uint16_t addr = fetch();
	uint8_t v = mem->read(addr);
	bit(v);
}

// BRK

void Cpu::brk()
{
	push16((uint16_t)(pc + 1));
	push_p();
	set_flag(FLAG_I, 1);
	pc = read16(0xFFFE);
}




uint16_t Cpu::read16(uint16_t addr)
{
	return (uint16_t)(this->mem->read(addr) | this->mem->read((uint16_t)(addr + 1)) << 8);
}

int Cpu::execute(uint8_t op) {
	int crossed = 0;
	
	switch (op) {

	case 0x48: push_a(); return 3; //PHA
	case 0x68: pull_a(); return 4; //PLA
	case 0x08: push_p(); return 3; //PHP
	case 0x28: pull_p(); return 4; //PLP

	case 0x18: set_flag(FLAG_C, 0); return 2; //CLC
	case 0x38: set_flag(FLAG_C, 1); return 2; //SEC
	case 0x58: set_flag(FLAG_I, 0); return 2; //CLI
	case 0x78: set_flag(FLAG_I, 1); return 2; //SEI
	case 0xD8: set_flag(FLAG_D, 0); return 2; //CLD
	case 0xF8: set_flag(FLAG_D, 1); return 2; //SED
	case 0xB8: set_flag(FLAG_V, 0); return 2; //CLV

	case 0xE8: inx(); return 2; //INX
	case 0xC8: iny(); return 2; //INY
	case 0xCA: dex(); return 2; //DEX
	case 0x88: dey(); return 2; //DEY

	case 0x29: and_imm(); return 2; //AND
	case 0x2D: and_abs(); return 4; //AND
	case 0x25: and_zp(); return 3; //AND
	case 0x35: and_zpx(); return 4; //AND
	case 0x21: and_izx(); return 6; //AND
	case 0x31: return 5 + and_izy(); //AND
	case 0x3D: return 4 + and_abx(); //AND
	case 0x39: return 4 + and_aby(); //AND

	case 0x09: or_imm(); return 2; //ORA
	case 0x0D: or_abs(); return 4; //ORA
	case 0x05: or_zp(); return 3; //ORA
	case 0x15: or_zpx(); return 4; //ORA
	case 0x01: or_izx(); return 6; //ORA
	case 0x11: return 5 + or_izy(); //ORA
	case 0x1D: return 4 + or_abx(); //ORA
	case 0x19: return 4 + or_aby(); //ORA

	case 0x49: xor_imm(); return 2; //EOR
	case 0x4D: xor_abs(); return 4; //EOR
	case 0x45: xor_zp(); return 3; //EOR
	case 0x55: xor_zpx(); return 4; //EOR
	case 0x41: xor_izx(); return 6; //EOR
	case 0x51: return 5 + xor_izy(); //EOR
	case 0x5D: return 4 + xor_abx(); //EOR
	case 0x59: return 4 + xor_aby(); //EOR

	case 0xA9: lda_imm(); return 2; //LDA
	case 0xAD: lda_abs(); return 4; //LDA
	case 0xA5: lda_zp(); return 3; //LDA
	case 0xB5: lda_zpx(); return 4; //LDA
	case 0xA1: lda_izx(); return 6; //LDA
	case 0xB1: return 5 + lda_izy(); //LDA
	case 0xBD: return 4 + lda_abx(); //LDA
	case 0xB9: return 4 + lda_aby(); //LDA

	case 0xA2: ldx_imm(); return 2; //LDX
	case 0xAE: ldx_abs(); return 4; //LDX
	case 0xA6: ldx_zp(); return 3; //LDX
	case 0xB6: ldx_zpy(); return 4; //LDX
	case 0xBE: return 4 + ldx_aby(); //LDX

	case 0xA0: ldy_imm(); return 2; //LDY
	case 0xAC: ldy_abs(); return 4; //LDY
	case 0xA4: ldy_zp(); return 3; //LDY
	case 0xB4: ldy_zpx(); return 4; //LDY
	case 0xBC: return 4 + ldy_abx(); //LDY

	case 0x8D: sta_abs(); return 4; //STA
	case 0x85: sta_zp(); return 3; //STA
	case 0x95: sta_zpx(); return 4; //STA
	case 0x81: sta_izx(); return 6; //STA
	case 0x91: sta_izy(); return 6; //STA
	case 0x9D: sta_abx(); return 5; //STA
	case 0x99: sta_aby(); return 5; //STA

	case 0x8E: stx_abs(); return 4; //STX
	case 0x86: stx_zp(); return 3; //STX
	case 0x96: stx_zpy(); return 4; //STX

	case 0x8C: sty_abs(); return 4; //STY
	case 0x84: sty_zp(); return 3; //STY
	case 0x94: sty_zpx(); return 4; //STY

	case 0xAA: tax(); return 2; //TAX
	case 0xA8: tay(); return 2; //TAY
	case 0xBA: tsx(); return 2; //TSX
	case 0x8A: txa(); return 2; //TXA
	case 0x9A: txs(); return 2; //TXS
	case 0x98: tya(); return 2; //TYA

	case 0x69: adc_imm(); return 2; //ADC
	case 0x6D: adc_abs(); return 4; //ADC
	case 0x65: adc_zp(); return 3; //ADC
	case 0x75: adc_zpx(); return 4; //ADC
	case 0x61: adc_izx(); return 6; //ADC
	case 0x71: return 5 + adc_izy(); //ADC
	case 0x7D: return 4 + adc_abx(); //ADC
	case 0x79: return 4 + adc_aby(); //ADC

	case 0x0E: asl_abs(); return 6; //ALS
	case 0x06: asl_zp(); return 5; //ALS
	case 0x16: asl_zpx(); return 6; //ALS
	case 0x0A: asl_a(); return 2; //ALS
	case 0x1E: asl_abx(); return 7; //ALS

	case 0x4E: lsr_abs(); return 6; //LSR
	case 0x46: lsr_zp(); return 5; //LSR
	case 0x56: lsr_zpx(); return 6; //LSR
	case 0x4A: lsr_a(); return 2; //LSR
	case 0x5E: lsr_abx(); return 7; //LSR

	case 0x2E: rol_abs(); return 6; //ROL
	case 0x26: rol_zp(); return 5; //ROL
	case 0x36: rol_zpx(); return 6; //ROL
	case 0x2A: rol_a(); return 2; //ROL
	case 0x3E: rol_abx(); return 7; //ROL

	case 0x6E: ror_abs(); return 6; //ROR
	case 0x66: ror_zp(); return 5; //ROR
	case 0x76: ror_zpx(); return 6; //ROR
	case 0x6A: ror_a(); return 2; //ROR
	case 0x7E: ror_abx(); return 7; //ROR

	case 0x4C: jmp_abs(); return 3; //JMP
	case 0x6C: jmp_ind(); return 5; //JMP
	case 0x20: jsr(); return 6; //JSR

	case 0x40: rti(); return 6; //RTI
	case 0x60: rts(); return 6; //RTS

	case 0xC9: cmp_imm(); return 2; //CMP
	case 0xCD: cmp_abs(); return 4; //CMP
	case 0xC5: cmp_zp(); return 3; //CMP
	case 0xD5: cmp_zpx(); return 4; //CMP
	case 0xC1: cmp_izx(); return 6; //CMP
	case 0xD1: return 5 + cmp_izy(); //CMP
	case 0xDD: return 4 + cmp_abx(); //CMP
	case 0xD9: return 4 + cmp_aby(); //CMP

	case 0xE0: cpx_imm(); return 2; //CPX
	case 0xEC: cpx_abs(); return 4; //CPX
	case 0xE4: cpx_zp(); return 3; //CPX

	case 0xC0: cpy_imm(); return 2; //CPY
	case 0xCC: cpy_abs(); return 4; //CPY
	case 0xC4: cpy_zp(); return 3; //CPY

	case 0xE9: sbc_imm(); return 2; //SBC
	case 0xED: sbc_abs(); return 4; //SBC
	case 0xE5: sbc_zp(); return 3; //SBC
	case 0xF5: sbc_zpx(); return 4; //SBC
	case 0xE1: sbc_izx(); return 6; //SBC
	case 0xF1: return 5 + sbc_izy(); //SBC
	case 0xFD: return 4 + sbc_abx(); //SBC
	case 0xF9: return 4 + sbc_aby(); //SBC

	case 0xEE: inc_abs(); return 6; //INC
	case 0xE6: inc_zp(); return 5; //INC
	case 0xF6: inc_zpx(); return 6; //INC
	case 0xFE: inc_abx(); return 7; //INC

	case 0xCE: dec_abs(); return 6; //DEC
	case 0xC6: dec_zp(); return 5; //DEC
	case 0xD6: dec_zpx(); return 6; //DEC
	case 0xDE: dec_abx(); return 7; //DEC

	case 0x90: return bcc(); //BCC
	case 0xB0: return bcs(); //BCS
	case 0xF0: return beq(); //BEQ
	case 0xD0: return bne(); //BNE
	case 0x30: return bmi(); //BMI
	case 0x10: return bpl(); //BPL
	case 0x50: return bvc(); //BVC
	case 0x70: return bvs(); //BVS

	case 0x2C: bit_abs(); return 4; //BIT
	case 0x24: bit_zp(); return 3; //BIT

	case 0x00: brk(); return 7; //BRK

	case 0xEA: return 2; //NOP

	default:
		return -1;
	}
}

int Cpu::check(const char* name, uint32_t want, uint32_t got)
{
	if (want == got)
		return 0;
	printf("  %s: want $%02X, got $%02X\n", name, want, got);
	return 1;
}