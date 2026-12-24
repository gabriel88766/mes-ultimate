static const Cpu6507OpcodeInfo OPCODE_TABLE[256] = {
    { OP6507_BRK,   MODE6507_IMP,  }, // 00  BRK 7
    { OP6507_ORA,   MODE6507_IZX,  }, // 01  ORA izx 6
    { OP6507_JAM,   MODE6507_IMP,  }, // 02  KIL
    { OP6507_SLO,   MODE6507_IZX,  }, // 03  SLO izx 8
    { OP6507_NOP,   MODE6507_ZP,   }, // 04  NOP zp 3
    { OP6507_ORA,   MODE6507_ZP,   }, // 05  ORA zp 3
    { OP6507_ASL,   MODE6507_ZP,   }, // 06  ASL zp 5
    { OP6507_SLO,   MODE6507_ZP,   }, // 07  SLO zp 5
    { OP6507_PHP,   MODE6507_IMP,  }, // 08  PHP 3
    { OP6507_ORA,   MODE6507_IMM,  }, // 09  ORA imm 2
    { OP6507_ASL,   MODE6507_ACC,  }, // 0A  ASL 2
    { OP6507_ANC,   MODE6507_IMM,  }, // 0B  ANC imm 2
    { OP6507_NOP,   MODE6507_ABS,  }, // 0C  NOP abs 4
    { OP6507_ORA,   MODE6507_ABS,  }, // 0D  ORA abs 4
    { OP6507_ASL,   MODE6507_ABS,  }, // 0E  ASL abs 6
    { OP6507_SLO,   MODE6507_ABS,  }, // 0F  SLO abs 6
    { OP6507_BPL,   MODE6507_REL,  }, // 10  BPL rel 2*
    { OP6507_ORA,   MODE6507_INDY, }, // 11  ORA izy 5*
    { OP6507_JAM,   MODE6507_IMP,  }, // 12  KIL
    { OP6507_SLO,   MODE6507_INDY, }, // 13  SLO izy 8
    { OP6507_NOP,   MODE6507_ZPX,  }, // 14  NOP zpx 4
    { OP6507_ORA,   MODE6507_ZPX,  }, // 15  ORA zpx 4
    { OP6507_ASL,   MODE6507_ZPX,  }, // 16  ASL zpx 6
    { OP6507_SLO,   MODE6507_ZPX,  }, // 17  SLO zpx 6
    { OP6507_CLC,   MODE6507_IMP,  }, // 18  CLC 2
    { OP6507_ORA,   MODE6507_ABSY, }, // 19  ORA aby 4*
    { OP6507_NOP,   MODE6507_IMP,  }, // 1A  NOP 2
    { OP6507_SLO,   MODE6507_ABSY, }, // 1B  SLO aby 7
    { OP6507_NOP,   MODE6507_ABSX, }, // 1C  NOP abx 4*
    { OP6507_ORA,   MODE6507_ABSX, }, // 1D  ORA abx 4*
    { OP6507_ASL,   MODE6507_ABSX, }, // 1E  ASL abx 7
    { OP6507_SLO,   MODE6507_ABSX, }, // 1F  SLO abx 7
    { OP6507_JSR,   MODE6507_ABS,  }, // 20  JSR abs 6
    { OP6507_AND,   MODE6507_IZX,  }, // 21  AND izx 6
    { OP6507_JAM,   MODE6507_IMP,  }, // 22  KIL
    { OP6507_RLA,   MODE6507_IZX,  }, // 23  RLA izx 8
    { OP6507_BIT,   MODE6507_ZP,   }, // 24  BIT zp 3
    { OP6507_AND,   MODE6507_ZP,   }, // 25  AND zp 3
    { OP6507_ROL,   MODE6507_ZP,   }, // 26  ROL zp 5
    { OP6507_RLA,   MODE6507_ZP,   }, // 27  RLA zp 5
    { OP6507_PLP,   MODE6507_IMP,  }, // 28  PLP 4
    { OP6507_AND,   MODE6507_IMM,  }, // 29  AND imm 2
    { OP6507_ROL,   MODE6507_ACC,  }, // 2A  ROL 2
    { OP6507_ANC,   MODE6507_IMM,  }, // 2B  ANC imm 2
    { OP6507_BIT,   MODE6507_ABS,  }, // 2C  BIT abs 4
    { OP6507_AND,   MODE6507_ABS,  }, // 2D  AND abs 4
    { OP6507_ROL,   MODE6507_ABS,  }, // 2E  ROL abs 6
    { OP6507_RLA,   MODE6507_ABS,  }, // 2F  RLA abs 6
    { OP6507_BMI,   MODE6507_REL,  }, // 30  BMI rel 2*
    { OP6507_AND,   MODE6507_INDY, }, // 31  AND izy 5*
    { OP6507_JAM,   MODE6507_IMP,  }, // 32  KIL
    { OP6507_RLA,   MODE6507_INDY, }, // 33  RLA izy 8
    { OP6507_NOP,   MODE6507_ZPX,  }, // 34  NOP zpx 4
    { OP6507_AND,   MODE6507_ZPX,  }, // 35  AND zpx 4
    { OP6507_ROL,   MODE6507_ZPX,  }, // 36  ROL zpx 6
    { OP6507_RLA,   MODE6507_ZPX,  }, // 37  RLA zpx 6
    { OP6507_SEC,   MODE6507_IMP,  }, // 38  SEC 2
    { OP6507_AND,   MODE6507_ABSY, }, // 39  AND aby 4*
    { OP6507_NOP,   MODE6507_IMP,  }, // 3A  NOP 2
    { OP6507_RLA,   MODE6507_ABSY, }, // 3B  RLA aby 7
    { OP6507_NOP,   MODE6507_ABSX, }, // 3C  NOP abx 4*
    { OP6507_AND,   MODE6507_ABSX, }, // 3D  AND abx 4*
    { OP6507_ROL,   MODE6507_ABSX, }, // 3E  ROL abx 7
    { OP6507_RLA,   MODE6507_ABSX, }, // 3F  RLA abx 7
    { OP6507_RTI,   MODE6507_IMP,  }, // 40  RTI 6
    { OP6507_EOR,   MODE6507_IZX,  }, // 41  EOR izx 6
    { OP6507_JAM,   MODE6507_IMP,  }, // 42  KIL
    { OP6507_SRE,   MODE6507_IZX,  }, // 43  SRE izx 8
    { OP6507_NOP,   MODE6507_ZP,   }, // 44  NOP zp 3
    { OP6507_EOR,   MODE6507_ZP,   }, // 45  EOR zp 3
    { OP6507_LSR,   MODE6507_ZP,   }, // 46  LSR zp 5
    { OP6507_SRE,   MODE6507_ZP,   }, // 47  SRE zp 5
    { OP6507_PHA,   MODE6507_IMP,  }, // 48  PHA 3
    { OP6507_EOR,   MODE6507_IMM,  }, // 49  EOR imm 2
    { OP6507_LSR,   MODE6507_ACC,  }, // 4A  LSR 2
    { OP6507_ALR,   MODE6507_IMM,  }, // 4B  ALR imm 2
    { OP6507_JMP,   MODE6507_ABS,  }, // 4C  JMP abs 3
    { OP6507_EOR,   MODE6507_ABS,  }, // 4D  EOR abs 4
    { OP6507_LSR,   MODE6507_ABS,  }, // 4E  LSR abs 6
    { OP6507_SRE,   MODE6507_ABS,  }, // 4F  SRE abs 6
    { OP6507_BVC,   MODE6507_REL,  }, // 50  BVC rel 2*
    { OP6507_EOR,   MODE6507_INDY, }, // 51  EOR izy 5*
    { OP6507_JAM,   MODE6507_IMP,  }, // 52  KIL
    { OP6507_SRE,   MODE6507_INDY, }, // 53  SRE izy 8
    { OP6507_NOP,   MODE6507_ZPX,  }, // 54  NOP zpx 4
    { OP6507_EOR,   MODE6507_ZPX,  }, // 55  EOR zpx 4
    { OP6507_LSR,   MODE6507_ZPX,  }, // 56  LSR zpx 6
    { OP6507_SRE,   MODE6507_ZPX,  }, // 57  SRE zpx 6
    { OP6507_CLI,   MODE6507_IMP,  }, // 58  CLI 2
    { OP6507_EOR,   MODE6507_ABSY, }, // 59  EOR aby 4*
    { OP6507_NOP,   MODE6507_IMP,  }, // 5A  NOP 2
    { OP6507_SRE,   MODE6507_ABSY, }, // 5B  SRE aby 7
    { OP6507_NOP,   MODE6507_ABSX, }, // 5C  NOP abx 4*
    { OP6507_EOR,   MODE6507_ABSX, }, // 5D  EOR abx 4*
    { OP6507_LSR,   MODE6507_ABSX, }, // 5E  LSR abx 7
    { OP6507_SRE,   MODE6507_ABSX, }, // 5F  SRE abx 7
    { OP6507_RTS,   MODE6507_IMP,  }, // 60  RTS 6
    { OP6507_ADC,   MODE6507_IZX,  }, // 61  ADC izx 6
    { OP6507_JAM,   MODE6507_IMP,  }, // 62  KIL
    { OP6507_RRA,   MODE6507_IZX,  }, // 63  RRA izx 8
    { OP6507_NOP,   MODE6507_ZP,   }, // 64  NOP zp 3
    { OP6507_ADC,   MODE6507_ZP,   }, // 65  ADC zp 3
    { OP6507_ROR,   MODE6507_ZP,   }, // 66  ROR zp 5
    { OP6507_RRA,   MODE6507_ZP,   }, // 67  RRA zp 5
    { OP6507_PLA,   MODE6507_IMP,  }, // 68  PLA 4
    { OP6507_ADC,   MODE6507_IMM,  }, // 69  ADC imm 2
    { OP6507_ROR,   MODE6507_ACC,  }, // 6A  ROR 2
    { OP6507_ARR,   MODE6507_IMM,  }, // 6B  ARR imm 2
    { OP6507_JMP,   MODE6507_IND,  }, // 6C  JMP ind 5
    { OP6507_ADC,   MODE6507_ABS,  }, // 6D  ADC abs 4
    { OP6507_ROR,   MODE6507_ABS,  }, // 6E  ROR abs 6
    { OP6507_RRA,   MODE6507_ABS,  }, // 6F  RRA abs 6
    { OP6507_BVS,   MODE6507_REL,  }, // 70  BVS rel 2*
    { OP6507_ADC,   MODE6507_INDY, }, // 71  ADC izy 5*
    { OP6507_JAM,   MODE6507_IMP,  }, // 72  KIL
    { OP6507_RRA,   MODE6507_INDY, }, // 73  RRA izy 8
    { OP6507_NOP,   MODE6507_ZPX,  }, // 74  NOP zpx 4
    { OP6507_ADC,   MODE6507_ZPX,  }, // 75  ADC zpx 4
    { OP6507_ROR,   MODE6507_ZPX,  }, // 76  ROR zpx 6
    { OP6507_RRA,   MODE6507_ZPX,  }, // 77  RRA zpx 6
    { OP6507_SEI,   MODE6507_IMP,  }, // 78  SEI 2
    { OP6507_ADC,   MODE6507_ABSY, }, // 79  ADC aby 4*
    { OP6507_NOP,   MODE6507_IMP,  }, // 7A  NOP 2
    { OP6507_RRA,   MODE6507_ABSY, }, // 7B  RRA aby 7
    { OP6507_NOP,   MODE6507_ABSX, }, // 7C  NOP abx 4*
    { OP6507_ADC,   MODE6507_ABSX, }, // 7D  ADC abx 4*
    { OP6507_ROR,   MODE6507_ABSX, }, // 7E  ROR abx 7
    { OP6507_RRA,   MODE6507_ABSX, }, // 7F  RRA abx 7
    { OP6507_NOP,   MODE6507_IMM,  }, // 80  NOP imm 2
    { OP6507_STA,   MODE6507_IZX,  }, // 81  STA izx 6
    { OP6507_NOP,   MODE6507_IMM,  }, // 82  NOP imm 2
    { OP6507_SAX,   MODE6507_IZX,  }, // 83  SAX izx 6
    { OP6507_STY,   MODE6507_ZP,   }, // 84  STY zp 3
    { OP6507_STA,   MODE6507_ZP,   }, // 85  STA zp 3
    { OP6507_STX,   MODE6507_ZP,   }, // 86  STX zp 3
    { OP6507_SAX,   MODE6507_ZP,   }, // 87  SAX zp 3
    { OP6507_DEY,   MODE6507_IMP,  }, // 88  DEY 2
    { OP6507_NOP,   MODE6507_IMM,  }, // 89  NOP imm 2
    { OP6507_TXA,   MODE6507_IMP,  }, // 8A  TXA 2
    { OP6507_ANE,   MODE6507_IMM,  }, // 8B  XAA imm 2
    { OP6507_STY,   MODE6507_ABS,  }, // 8C  STY abs 4
    { OP6507_STA,   MODE6507_ABS,  }, // 8D  STA abs 4
    { OP6507_STX,   MODE6507_ABS,  }, // 8E  STX abs 4
    { OP6507_SAX,   MODE6507_ABS,  }, // 8F  SAX abs 4
    { OP6507_BCC,   MODE6507_REL,  }, // 90  BCC rel 2*
    { OP6507_STA,   MODE6507_INDY, }, // 91  STA izy 6
    { OP6507_JAM,   MODE6507_IMP,  }, // 92  KIL
    { OP6507_SHA,   MODE6507_INDY, }, // 93  AHX izy 6
    { OP6507_STY,   MODE6507_ZPX,  }, // 94  STY zpx 4
    { OP6507_STA,   MODE6507_ZPX,  }, // 95  STA zpx 4
    { OP6507_STX,   MODE6507_ZPY,  }, // 96  STX zpy 4
    { OP6507_SAX,   MODE6507_ZPY,  }, // 97  SAX zpy 4
    { OP6507_TYA,   MODE6507_IMP,  }, // 98  TYA 2
    { OP6507_STA,   MODE6507_ABSY, }, // 99  STA aby 5
    { OP6507_TXS,   MODE6507_IMP,  }, // 9A  TXS 2
    { OP6507_SHS,   MODE6507_ABSY, }, // 9B  TAS aby 5
    { OP6507_SHY,   MODE6507_ABSX, }, // 9C  SHY abx 5
    { OP6507_STA,   MODE6507_ABSX, }, // 9D  STA abx 5
    { OP6507_SHX,   MODE6507_ABSY, }, // 9E  SHX aby 5
    { OP6507_SHA,   MODE6507_ABSY, }, // 9F  AHX aby 5
    { OP6507_LDY,   MODE6507_IMM,  }, // A0  LDY imm 2
    { OP6507_LDA,   MODE6507_IZX,  }, // A1  LDA izx 6
    { OP6507_LDX,   MODE6507_IMM,  }, // A2  LDX imm 2
    { OP6507_LAX,   MODE6507_IZX,  }, // A3  LAX izx 6
    { OP6507_LDY,   MODE6507_ZP,   }, // A4  LDY zp 3
    { OP6507_LDA,   MODE6507_ZP,   }, // A5  LDA zp 3
    { OP6507_LDX,   MODE6507_ZP,   }, // A6  LDX zp 3
    { OP6507_LAX,   MODE6507_ZP,   }, // A7  LAX zp 3
    { OP6507_TAY,   MODE6507_IMP,  }, // A8  TAY 2
    { OP6507_LDA,   MODE6507_IMM,  }, // A9  LDA imm 2
    { OP6507_TAX,   MODE6507_IMP,  }, // AA  TAX 2
    { OP6507_LAX,   MODE6507_IMM,  }, // AB  LAX imm 2
    { OP6507_LDY,   MODE6507_ABS,  }, // AC  LDY abs 4
    { OP6507_LDA,   MODE6507_ABS,  }, // AD  LDA abs 4
    { OP6507_LDX,   MODE6507_ABS,  }, // AE  LDX abs 4
    { OP6507_LAX,   MODE6507_ABS,  }, // AF  LAX abs 4
    { OP6507_BCS,   MODE6507_REL,  }, // B0  BCS rel 2*
    { OP6507_LDA,   MODE6507_INDY, }, // B1  LDA izy 5*
    { OP6507_JAM,   MODE6507_IMP,  }, // B2  KIL
    { OP6507_LAX,   MODE6507_INDY, }, // B3  LAX izy 5*
    { OP6507_LDY,   MODE6507_ZPX,  }, // B4  LDY zpx 4
    { OP6507_LDA,   MODE6507_ZPX,  }, // B5  LDA zpx 4
    { OP6507_LDX,   MODE6507_ZPY,  }, // B6  LDX zpy 4
    { OP6507_LAX,   MODE6507_ZPY,  }, // B7  LAX zpy 4
    { OP6507_CLV,   MODE6507_IMP,  }, // B8  CLV 2
    { OP6507_LDA,   MODE6507_ABSY, }, // B9  LDA aby 4*
    { OP6507_TSX,   MODE6507_IMP,  }, // BA  TSX 2
    { OP6507_LAS,   MODE6507_ABSY, }, // BB  LAS aby 4*
    { OP6507_LDY,   MODE6507_ABSX, }, // BC  LDY abx 4*
    { OP6507_LDA,   MODE6507_ABSX, }, // BD  LDA abx 4*
    { OP6507_LDX,   MODE6507_ABSY, }, // BE  LDX aby 4*
    { OP6507_LAX,   MODE6507_ABSY, }, // BF  LAX aby 4*
    { OP6507_CPY,   MODE6507_IMM,  }, // C0  CPY imm 2
    { OP6507_CMP,   MODE6507_IZX,  }, // C1  CMP izx 6
    { OP6507_NOP,   MODE6507_IMM,  }, // C2  NOP imm 2
    { OP6507_DCP,   MODE6507_IZX,  }, // C3  DCP izx 8
    { OP6507_CPY,   MODE6507_ZP,   }, // C4  CPY zp 3
    { OP6507_CMP,   MODE6507_ZP,   }, // C5  CMP zp 3
    { OP6507_DEC,   MODE6507_ZP,   }, // C6  DEC zp 5
    { OP6507_DCP,   MODE6507_ZP,   }, // C7  DCP zp 5
    { OP6507_INY,   MODE6507_IMP,  }, // C8  INY 2
    { OP6507_CMP,   MODE6507_IMM,  }, // C9  CMP imm 2
    { OP6507_DEX,   MODE6507_IMP,  }, // CA  DEX 2
    { OP6507_SBX,   MODE6507_IMM,  }, // CB  AXS imm 2
    { OP6507_CPY,   MODE6507_ABS,  }, // CC  CPY abs 4
    { OP6507_CMP,   MODE6507_ABS,  }, // CD  CMP abs 4
    { OP6507_DEC,   MODE6507_ABS,  }, // CE  DEC abs 6
    { OP6507_DCP,   MODE6507_ABS,  }, // CF  DCP abs 6
    { OP6507_BNE,   MODE6507_REL,  }, // D0  BNE rel 2*
    { OP6507_CMP,   MODE6507_INDY, }, // D1  CMP izy 5*
    { OP6507_JAM,   MODE6507_IMP,  }, // D2  KIL
    { OP6507_DCP,   MODE6507_INDY, }, // D3  DCP izy 8
    { OP6507_NOP,   MODE6507_ZPX,  }, // D4  NOP zpx 4
    { OP6507_CMP,   MODE6507_ZPX,  }, // D5  CMP zpx 4
    { OP6507_DEC,   MODE6507_ZPX,  }, // D6  DEC zpx 6
    { OP6507_DCP,   MODE6507_ZPX,  }, // D7  DCP zpx 6
    { OP6507_CLD,   MODE6507_IMP,  }, // D8  CLD 2
    { OP6507_CMP,   MODE6507_ABSY, }, // D9  CMP aby 4*
    { OP6507_NOP,   MODE6507_IMP,  }, // DA  NOP 2
    { OP6507_DCP,   MODE6507_ABSY, }, // DB  DCP aby 7
    { OP6507_NOP,   MODE6507_ABSX, }, // DC  NOP abx 4*
    { OP6507_CMP,   MODE6507_ABSX, }, // DD  CMP abx 4*
    { OP6507_DEC,   MODE6507_ABSX, }, // DE  DEC abx 7
    { OP6507_DCP,   MODE6507_ABSX, }, // DF  DCP abx 7
    { OP6507_CPX,   MODE6507_IMM,  }, // E0  CPX imm 2
    { OP6507_SBC,   MODE6507_IZX,  }, // E1  SBC izx 6
    { OP6507_NOP,   MODE6507_IMM,  }, // E2  NOP imm 2
    { OP6507_ISB,   MODE6507_IZX,  }, // E3  ISC izx 8
    { OP6507_CPX,   MODE6507_ZP,   }, // E4  CPX zp 3
    { OP6507_SBC,   MODE6507_ZP,   }, // E5  SBC zp 3
    { OP6507_INC,   MODE6507_ZP,   }, // E6  INC zp 5
    { OP6507_ISB,   MODE6507_ZP,   }, // E7  ISC zp 5
    { OP6507_INX,   MODE6507_IMP,  }, // E8  INX 2
    { OP6507_SBC,   MODE6507_IMM,  }, // E9  SBC imm 2
    { OP6507_NOP,   MODE6507_IMP,  }, // EA  NOP 2
    { OP6507_SBC,   MODE6507_IMM,  }, // EB  SBC imm 2
    { OP6507_CPX,   MODE6507_ABS,  }, // EC  CPX abs 4
    { OP6507_SBC,   MODE6507_ABS,  }, // ED  SBC abs 4
    { OP6507_INC,   MODE6507_ABS,  }, // EE  INC abs 6
    { OP6507_ISB,   MODE6507_ABS,  }, // EF  ISC abs 6
    { OP6507_BEQ,   MODE6507_REL,  }, // F0  BEQ rel 2*
    { OP6507_SBC,   MODE6507_INDY, }, // F1  SBC izy 5*
    { OP6507_JAM,   MODE6507_IMP,  }, // F2  KIL
    { OP6507_ISB,   MODE6507_INDY, }, // F3  ISC izy 8
    { OP6507_NOP,   MODE6507_ZPX,  }, // F4  NOP zpx 4
    { OP6507_SBC,   MODE6507_ZPX,  }, // F5  SBC zpx 4
    { OP6507_INC,   MODE6507_ZPX,  }, // F6  INC zpx 6
    { OP6507_ISB,   MODE6507_ZPX,  }, // F7  ISC zpx 6
    { OP6507_SED,   MODE6507_IMP,  }, // F8  SED 2
    { OP6507_SBC,   MODE6507_ABSY, }, // F9  SBC aby 4*
    { OP6507_NOP,   MODE6507_IMP,  }, // FA  NOP 2
    { OP6507_ISB,   MODE6507_ABSY, }, // FB  ISC aby 7
    { OP6507_NOP,   MODE6507_ABSX, }, // FC  NOP abx 4*
    { OP6507_SBC,   MODE6507_ABSX, }, // FD  SBC abx 4*
    { OP6507_INC,   MODE6507_ABSX, }, // FE  INC abx 7
    { OP6507_ISB,   MODE6507_ABSX, }, // FF  ISC abx 7
};
