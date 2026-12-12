# Makefile — ATtiny202-SSNR Frozen Hardware Pump Watchdog
#
# Targets:
#   make test   — compile & run host verification suite with clang -Wall -Wextra -Werror
#   make avr    — build ATtiny202 .elf / .hex (requires avr-gcc + attiny202 DFP)
#   make flash  — flash via UPDI (pymcuprog) without locking
#   make lock   — factory-lock NVM read/write via LOCKBIT after commissioning verify
#   make clean  — remove build artifacts
#
# Clock & timing note:
#   OSCCFG = 0x02 selects the 20 MHz internal RC (+/-3% factory tolerance across
#   0-70 C -> effective trip window 6.30-6.70 s); main.c sets CLKCTRL.MCLKCTRLB
#   to PDIV_4X -> 5.0 MHz CLK_PER, which is 100% within Microchip ATtiny202 SOA
#   across 1.8-5.5 V (including down to the 2.6 V BOD brown-out threshold).

HOST_CC     ?= clang
HOST_CFLAGS := -std=c11 -O2 -Wall -Wextra -Werror -pedantic

AVR_CC      ?= avr-gcc
AVR_OBJCOPY ?= avr-objcopy
AVR_OBJDUMP ?= avr-objdump
AVR_SIZE    ?= avr-size
MCU         := attiny202
F_CPU       := 5000000UL
AVR_CFLAGS  := -mmcu=$(MCU) -DF_CPU=$(F_CPU) -Os -std=c11 -Wall -Wextra -Werror \
               -ffunction-sections -fdata-sections -Wl,--gc-sections

UPDI_PORT   ?= /dev/cu.usbserial-UPDI

.PHONY: all test avr disasm flash lock clean

all: test

test: test_watchdog
	./test_watchdog

test_watchdog: test_watchdog.c watchdog_core.h
	$(HOST_CC) $(HOST_CFLAGS) test_watchdog.c -o $@

avr: attiny202_watchdog.hex

attiny202_watchdog.elf: main.c watchdog_core.h
	$(AVR_CC) $(AVR_CFLAGS) main.c -o $@
	$(AVR_SIZE) -C --mcu=$(MCU) $@

attiny202_watchdog.hex: attiny202_watchdog.elf
	$(AVR_OBJCOPY) -O ihex -R .eeprom $< $@

disasm: attiny202_watchdog.elf
	$(AVR_OBJDUMP) -d -S $<

# Factory commissioning fuses:
#   BODCFG  (0x01) = 0x55 (2.6 V active + sampled BOD -> safe brown-out reset)
#   OSCCFG  (0x02) = 0x02 (20 MHz internal RC, prescaled /4 -> 5.0 MHz in main.c)
#   SYSCFG0 (0x05) = 0xC4 (UPDI enabled during flash; RSTPINCFG = UPDI)
flash: attiny202_watchdog.hex
	pymcuprog write -d $(MCU) -t uart -u $(UPDI_PORT) -m fuses -o 0x01 -l 0x55
	pymcuprog write -d $(MCU) -t uart -u $(UPDI_PORT) -m fuses -o 0x02 -l 0x02
	pymcuprog write -d $(MCU) -t uart -u $(UPDI_PORT) -m fuses -o 0x05 -l 0xC4
	pymcuprog write -d $(MCU) -t uart -u $(UPDI_PORT) --erase --verify -f $<

# Factory NVM lock after Gate 1 hardware trip verification passes:
#   LOCKBIT (0x0A) = 0x00 (locks UPDI flash/EEPROM read & write; unlocked = 0xC5).
#   Note: on tinyAVR 0-series, LOCKBIT=0x00 blocks in-place patching or readback
#   over UPDI, while a full UPDI Chip Erase still wipes and recovers the part on
#   the factory bench. To make UPDI non-recoverable without a 12 V HV UPDI pulse,
#   also clear SYSCFG0.RSTPINCFG (0x05 -> 0xC0) on sealed production units.
lock:
	pymcuprog write -d $(MCU) -t uart -u $(UPDI_PORT) -m lockbits -o 0x00 -l 0x00

clean:
	rm -f test_watchdog attiny202_watchdog.elf attiny202_watchdog.hex
