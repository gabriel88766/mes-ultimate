static const OpcodeInfo OPCODE_TABLE[256] = {
    { OP_BRK,   MODE_IMP,  }, // 00  BRK 7
    { OP_ORA,   MODE_IZX,  }, // 01  ORA izx 6
    { OP_JAM,   MODE_IMP,  }, // 02  KIL
    { OP_SLO,   MODE_IZX,  }, // 03  SLO izx 8
    { OP_NOP,   MODE_ZP,   }, // 04  NOP zp 3
    { OP_ORA,   MODE_ZP,   }, // 05  ORA zp 3
    { OP_ASL,   MODE_ZP,   }, // 06  ASL zp 5
    { OP_SLO,   MODE_ZP,   }, // 07  SLO zp 5
    { OP_PHP,   MODE_IMP,  }, // 08  PHP 3
    { OP_ORA,   MODE_IMM,  }, // 09  ORA imm 2
    { OP_ASL,   MODE_ACC,  }, // 0A  ASL 2
    { OP_ANC,   MODE_IMM,  }, // 0B  ANC imm 2
    { OP_NOP,   MODE_ABS,  }, // 0C  NOP abs 4
    { OP_ORA,   MODE_ABS,  }, // 0D  ORA abs 4
    { OP_ASL,   MODE_ABS,  }, // 0E  ASL abs 6
    { OP_SLO,   MODE_ABS,  }, // 0F  SLO abs 6
    { OP_BPL,   MODE_REL,  }, // 10  BPL rel 2*
    { OP_ORA,   MODE_INDY, }, // 11  ORA izy 5*
    { OP_JAM,   MODE_IMP,  }, // 12  KIL
    { OP_SLO,   MODE_INDY, }, // 13  SLO izy 8
    { OP_NOP,   MODE_ZPX,  }, // 14  NOP zpx 4
    { OP_ORA,   MODE_ZPX,  }, // 15  ORA zpx 4
    { OP_ASL,   MODE_ZPX,  }, // 16  ASL zpx 6
    { OP_SLO,   MODE_ZPX,  }, // 17  SLO zpx 6
    { OP_CLC,   MODE_IMP,  }, // 18  CLC 2
    { OP_ORA,   MODE_ABSY, }, // 19  ORA aby 4*
    { OP_NOP,   MODE_IMP,  }, // 1A  NOP 2
    { OP_SLO,   MODE_ABSY, }, // 1B  SLO aby 7
    { OP_NOP,   MODE_ABSX, }, // 1C  NOP abx 4*
    { OP_ORA,   MODE_ABSX, }, // 1D  ORA abx 4*
    { OP_ASL,   MODE_ABSX, }, // 1E  ASL abx 7
    { OP_SLO,   MODE_ABSX, }, // 1F  SLO abx 7
    { OP_JSR,   MODE_ABS,  }, // 20  JSR abs 6
    { OP_AND,   MODE_IZX,  }, // 21  AND izx 6
    { OP_JAM,   MODE_IMP,  }, // 22  KIL
    { OP_RLA,   MODE_IZX,  }, // 23  RLA izx 8
    { OP_BIT,   MODE_ZP,   }, // 24  BIT zp 3
    { OP_AND,   MODE_ZP,   }, // 25  AND zp 3
    { OP_ROL,   MODE_ZP,   }, // 26  ROL zp 5
    { OP_RLA,   MODE_ZP,   }, // 27  RLA zp 5
    { OP_PLP,   MODE_IMP,  }, // 28  PLP 4
    { OP_AND,   MODE_IMM,  }, // 29  AND imm 2
    { OP_ROL,   MODE_ACC,  }, // 2A  ROL 2
    { OP_ANC,   MODE_IMM,  }, // 2B  ANC imm 2
    { OP_BIT,   MODE_ABS,  }, // 2C  BIT abs 4
    { OP_AND,   MODE_ABS,  }, // 2D  AND abs 4
    { OP_ROL,   MODE_ABS,  }, // 2E  ROL abs 6
    { OP_RLA,   MODE_ABS,  }, // 2F  RLA abs 6
    { OP_BMI,   MODE_REL,  }, // 30  BMI rel 2*
    { OP_AND,   MODE_INDY, }, // 31  AND izy 5*
    { OP_JAM,   MODE_IMP,  }, // 32  KIL
    { OP_RLA,   MODE_INDY, }, // 33  RLA izy 8
    { OP_NOP,   MODE_ZPX,  }, // 34  NOP zpx 4
    { OP_AND,   MODE_ZPX,  }, // 35  AND zpx 4
    { OP_ROL,   MODE_ZPX,  }, // 36  ROL zpx 6
    { OP_RLA,   MODE_ZPX,  }, // 37  RLA zpx 6
    { OP_SEC,   MODE_IMP,  }, // 38  SEC 2
    { OP_AND,   MODE_ABSY, }, // 39  AND aby 4*
    { OP_NOP,   MODE_IMP,  }, // 3A  NOP 2
    { OP_RLA,   MODE_ABSY, }, // 3B  RLA aby 7
    { OP_NOP,   MODE_ABSX, }, // 3C  NOP abx 4*
    { OP_AND,   MODE_ABSX, }, // 3D  AND abx 4*
    { OP_ROL,   MODE_ABSX, }, // 3E  ROL abx 7
    { OP_RLA,   MODE_ABSX, }, // 3F  RLA abx 7
    { OP_RTI,   MODE_IMP,  }, // 40  RTI 6
    { OP_EOR,   MODE_IZX,  }, // 41  EOR izx 6
    { OP_JAM,   MODE_IMP,  }, // 42  KIL
    { OP_SRE,   MODE_IZX,  }, // 43  SRE izx 8
    { OP_NOP,   MODE_ZP,   }, // 44  NOP zp 3
    { OP_EOR,   MODE_ZP,   }, // 45  EOR zp 3
    { OP_LSR,   MODE_ZP,   }, // 46  LSR zp 5
    { OP_SRE,   MODE_ZP,   }, // 47  SRE zp 5
    { OP_PHA,   MODE_IMP,  }, // 48  PHA 3
    { OP_EOR,   MODE_IMM,  }, // 49  EOR imm 2
    { OP_LSR,   MODE_ACC,  }, // 4A  LSR 2
    { OP_ALR,   MODE_IMM,  }, // 4B  ALR imm 2
    { OP_JMP,   MODE_ABS,  }, // 4C  JMP abs 3
    { OP_EOR,   MODE_ABS,  }, // 4D  EOR abs 4
    { OP_LSR,   MODE_ABS,  }, // 4E  LSR abs 6
    { OP_SRE,   MODE_ABS,  }, // 4F  SRE abs 6
    { OP_BVC,   MODE_REL,  }, // 50  BVC rel 2*
    { OP_EOR,   MODE_INDY, }, // 51  EOR izy 5*
    { OP_JAM,   MODE_IMP,  }, // 52  KIL
    { OP_SRE,   MODE_INDY, }, // 53  SRE izy 8
    { OP_NOP,   MODE_ZPX,  }, // 54  NOP zpx 4
    { OP_EOR,   MODE_ZPX,  }, // 55  EOR zpx 4
    { OP_LSR,   MODE_ZPX,  }, // 56  LSR zpx 6
    { OP_SRE,   MODE_ZPX,  }, // 57  SRE zpx 6
    { OP_CLI,   MODE_IMP,  }, // 58  CLI 2
    { OP_EOR,   MODE_ABSY, }, // 59  EOR aby 4*
    { OP_NOP,   MODE_IMP,  }, // 5A  NOP 2
    { OP_SRE,   MODE_ABSY, }, // 5B  SRE aby 7
    { OP_NOP,   MODE_ABSX, }, // 5C  NOP abx 4*
    { OP_EOR,   MODE_ABSX, }, // 5D  EOR abx 4*
    { OP_LSR,   MODE_ABSX, }, // 5E  LSR abx 7
    { OP_SRE,   MODE_ABSX, }, // 5F  SRE abx 7
    { OP_RTS,   MODE_IMP,  }, // 60  RTS 6
    { OP_ADC,   MODE_IZX,  }, // 61  ADC izx 6
    { OP_JAM,   MODE_IMP,  }, // 62  KIL
    { OP_RRA,   MODE_IZX,  }, // 63  RRA izx 8
    { OP_NOP,   MODE_ZP,   }, // 64  NOP zp 3
    { OP_ADC,   MODE_ZP,   }, // 65  ADC zp 3
    { OP_ROR,   MODE_ZP,   }, // 66  ROR zp 5
    { OP_RRA,   MODE_ZP,   }, // 67  RRA zp 5
    { OP_PLA,   MODE_IMP,  }, // 68  PLA 4
    { OP_ADC,   MODE_IMM,  }, // 69  ADC imm 2
    { OP_ROR,   MODE_ACC,  }, // 6A  ROR 2
    { OP_ARR,   MODE_IMM,  }, // 6B  ARR imm 2
    { OP_JMP,   MODE_IND,  }, // 6C  JMP ind 5
    { OP_ADC,   MODE_ABS,  }, // 6D  ADC abs 4
    { OP_ROR,   MODE_ABS,  }, // 6E  ROR abs 6
    { OP_RRA,   MODE_ABS,  }, // 6F  RRA abs 6
    { OP_BVS,   MODE_REL,  }, // 70  BVS rel 2*
    { OP_ADC,   MODE_INDY, }, // 71  ADC izy 5*
    { OP_JAM,   MODE_IMP,  }, // 72  KIL
    { OP_RRA,   MODE_INDY, }, // 73  RRA izy 8
    { OP_NOP,   MODE_ZPX,  }, // 74  NOP zpx 4
    { OP_ADC,   MODE_ZPX,  }, // 75  ADC zpx 4
    { OP_ROR,   MODE_ZPX,  }, // 76  ROR zpx 6
    { OP_RRA,   MODE_ZPX,  }, // 77  RRA zpx 6
    { OP_SEI,   MODE_IMP,  }, // 78  SEI 2
    { OP_ADC,   MODE_ABSY, }, // 79  ADC aby 4*
    { OP_NOP,   MODE_IMP,  }, // 7A  NOP 2
    { OP_RRA,   MODE_ABSY, }, // 7B  RRA aby 7
    { OP_NOP,   MODE_ABSX, }, // 7C  NOP abx 4*
    { OP_ADC,   MODE_ABSX, }, // 7D  ADC abx 4*
    { OP_ROR,   MODE_ABSX, }, // 7E  ROR abx 7
    { OP_RRA,   MODE_ABSX, }, // 7F  RRA abx 7
    { OP_NOP,   MODE_IMM,  }, // 80  NOP imm 2
    { OP_STA,   MODE_IZX,  }, // 81  STA izx 6
    { OP_NOP,   MODE_IMM,  }, // 82  NOP imm 2
    { OP_SAX,   MODE_IZX,  }, // 83  SAX izx 6
    { OP_STY,   MODE_ZP,   }, // 84  STY zp 3
    { OP_STA,   MODE_ZP,   }, // 85  STA zp 3
    { OP_STX,   MODE_ZP,   }, // 86  STX zp 3
    { OP_SAX,   MODE_ZP,   }, // 87  SAX zp 3
    { OP_DEY,   MODE_IMP,  }, // 88  DEY 2
    { OP_NOP,   MODE_IMM,  }, // 89  NOP imm 2
    { OP_TXA,   MODE_IMP,  }, // 8A  TXA 2
    { OP_ANE,   MODE_IMM,  }, // 8B  XAA imm 2
    { OP_STY,   MODE_ABS,  }, // 8C  STY abs 4
    { OP_STA,   MODE_ABS,  }, // 8D  STA abs 4
    { OP_STX,   MODE_ABS,  }, // 8E  STX abs 4
    { OP_SAX,   MODE_ABS,  }, // 8F  SAX abs 4
    { OP_BCC,   MODE_REL,  }, // 90  BCC rel 2*
    { OP_STA,   MODE_INDY, }, // 91  STA izy 6
    { OP_JAM,   MODE_IMP,  }, // 92  KIL
    { OP_SHA,   MODE_INDY, }, // 93  AHX izy 6
    { OP_STY,   MODE_ZPX,  }, // 94  STY zpx 4
    { OP_STA,   MODE_ZPX,  }, // 95  STA zpx 4
    { OP_STX,   MODE_ZPY,  }, // 96  STX zpy 4
    { OP_SAX,   MODE_ZPY,  }, // 97  SAX zpy 4
    { OP_TYA,   MODE_IMP,  }, // 98  TYA 2
    { OP_STA,   MODE_ABSY, }, // 99  STA aby 5
    { OP_TXS,   MODE_IMP,  }, // 9A  TXS 2
    { OP_SHS,   MODE_ABSY, }, // 9B  TAS aby 5
    { OP_SHY,   MODE_ABSX, }, // 9C  SHY abx 5
    { OP_STA,   MODE_ABSX, }, // 9D  STA abx 5
    { OP_SHX,   MODE_ABSY, }, // 9E  SHX aby 5
    { OP_SHA,   MODE_ABSY, }, // 9F  AHX aby 5
    { OP_LDY,   MODE_IMM,  }, // A0  LDY imm 2
    { OP_LDA,   MODE_IZX,  }, // A1  LDA izx 6
    { OP_LDX,   MODE_IMM,  }, // A2  LDX imm 2
    { OP_LAX,   MODE_IZX,  }, // A3  LAX izx 6
    { OP_LDY,   MODE_ZP,   }, // A4  LDY zp 3
    { OP_LDA,   MODE_ZP,   }, // A5  LDA zp 3
    { OP_LDX,   MODE_ZP,   }, // A6  LDX zp 3
    { OP_LAX,   MODE_ZP,   }, // A7  LAX zp 3
    { OP_TAY,   MODE_IMP,  }, // A8  TAY 2
    { OP_LDA,   MODE_IMM,  }, // A9  LDA imm 2
    { OP_TAX,   MODE_IMP,  }, // AA  TAX 2
    { OP_LAX,   MODE_IMM,  }, // AB  LAX imm 2
    { OP_LDY,   MODE_ABS,  }, // AC  LDY abs 4
    { OP_LDA,   MODE_ABS,  }, // AD  LDA abs 4
    { OP_LDX,   MODE_ABS,  }, // AE  LDX abs 4
    { OP_LAX,   MODE_ABS,  }, // AF  LAX abs 4
    { OP_BCS,   MODE_REL,  }, // B0  BCS rel 2*
    { OP_LDA,   MODE_INDY, }, // B1  LDA izy 5*
    { OP_JAM,   MODE_IMP,  }, // B2  KIL
    { OP_LAX,   MODE_INDY, }, // B3  LAX izy 5*
    { OP_LDY,   MODE_ZPX,  }, // B4  LDY zpx 4
    { OP_LDA,   MODE_ZPX,  }, // B5  LDA zpx 4
    { OP_LDX,   MODE_ZPY,  }, // B6  LDX zpy 4
    { OP_LAX,   MODE_ZPY,  }, // B7  LAX zpy 4
    { OP_CLV,   MODE_IMP,  }, // B8  CLV 2
    { OP_LDA,   MODE_ABSY, }, // B9  LDA aby 4*
    { OP_TSX,   MODE_IMP,  }, // BA  TSX 2
    { OP_LAS,   MODE_ABSY, }, // BB  LAS aby 4*
    { OP_LDY,   MODE_ABSX, }, // BC  LDY abx 4*
    { OP_LDA,   MODE_ABSX, }, // BD  LDA abx 4*
    { OP_LDX,   MODE_ABSY, }, // BE  LDX aby 4*
    { OP_LAX,   MODE_ABSY, }, // BF  LAX aby 4*
    { OP_CPY,   MODE_IMM,  }, // C0  CPY imm 2
    { OP_CMP,   MODE_IZX,  }, // C1  CMP izx 6
    { OP_NOP,   MODE_IMM,  }, // C2  NOP imm 2
    { OP_DCP,   MODE_IZX,  }, // C3  DCP izx 8
    { OP_CPY,   MODE_ZP,   }, // C4  CPY zp 3
    { OP_CMP,   MODE_ZP,   }, // C5  CMP zp 3
    { OP_DEC,   MODE_ZP,   }, // C6  DEC zp 5
    { OP_DCP,   MODE_ZP,   }, // C7  DCP zp 5
    { OP_INY,   MODE_IMP,  }, // C8  INY 2
    { OP_CMP,   MODE_IMM,  }, // C9  CMP imm 2
    { OP_DEX,   MODE_IMP,  }, // CA  DEX 2
    { OP_SBX,   MODE_IMM,  }, // CB  AXS imm 2
    { OP_CPY,   MODE_ABS,  }, // CC  CPY abs 4
    { OP_CMP,   MODE_ABS,  }, // CD  CMP abs 4
    { OP_DEC,   MODE_ABS,  }, // CE  DEC abs 6
    { OP_DCP,   MODE_ABS,  }, // CF  DCP abs 6
    { OP_BNE,   MODE_REL,  }, // D0  BNE rel 2*
    { OP_CMP,   MODE_INDY, }, // D1  CMP izy 5*
    { OP_JAM,   MODE_IMP,  }, // D2  KIL
    { OP_DCP,   MODE_INDY, }, // D3  DCP izy 8
    { OP_NOP,   MODE_ZPX,  }, // D4  NOP zpx 4
    { OP_CMP,   MODE_ZPX,  }, // D5  CMP zpx 4
    { OP_DEC,   MODE_ZPX,  }, // D6  DEC zpx 6
    { OP_DCP,   MODE_ZPX,  }, // D7  DCP zpx 6
    { OP_CLD,   MODE_IMP,  }, // D8  CLD 2
    { OP_CMP,   MODE_ABSY, }, // D9  CMP aby 4*
    { OP_NOP,   MODE_IMP,  }, // DA  NOP 2
    { OP_DCP,   MODE_ABSY, }, // DB  DCP aby 7
    { OP_NOP,   MODE_ABSX, }, // DC  NOP abx 4*
    { OP_CMP,   MODE_ABSX, }, // DD  CMP abx 4*
    { OP_DEC,   MODE_ABSX, }, // DE  DEC abx 7
    { OP_DCP,   MODE_ABSX, }, // DF  DCP abx 7
    { OP_CPX,   MODE_IMM,  }, // E0  CPX imm 2
    { OP_SBC,   MODE_IZX,  }, // E1  SBC izx 6
    { OP_NOP,   MODE_IMM,  }, // E2  NOP imm 2
    { OP_ISB,   MODE_IZX,  }, // E3  ISC izx 8
    { OP_CPX,   MODE_ZP,   }, // E4  CPX zp 3
    { OP_SBC,   MODE_ZP,   }, // E5  SBC zp 3
    { OP_INC,   MODE_ZP,   }, // E6  INC zp 5
    { OP_ISB,   MODE_ZP,   }, // E7  ISC zp 5
    { OP_INX,   MODE_IMP,  }, // E8  INX 2
    { OP_SBC,   MODE_IMM,  }, // E9  SBC imm 2
    { OP_NOP,   MODE_IMP,  }, // EA  NOP 2
    { OP_SBC,   MODE_IMM,  }, // EB  SBC imm 2
    { OP_CPX,   MODE_ABS,  }, // EC  CPX abs 4
    { OP_SBC,   MODE_ABS,  }, // ED  SBC abs 4
    { OP_INC,   MODE_ABS,  }, // EE  INC abs 6
    { OP_ISB,   MODE_ABS,  }, // EF  ISC abs 6
    { OP_BEQ,   MODE_REL,  }, // F0  BEQ rel 2*
    { OP_SBC,   MODE_INDY, }, // F1  SBC izy 5*
    { OP_JAM,   MODE_IMP,  }, // F2  KIL
    { OP_ISB,   MODE_INDY, }, // F3  ISC izy 8
    { OP_NOP,   MODE_ZPX,  }, // F4  NOP zpx 4
    { OP_SBC,   MODE_ZPX,  }, // F5  SBC zpx 4
    { OP_INC,   MODE_ZPX,  }, // F6  INC zpx 6
    { OP_ISB,   MODE_ZPX,  }, // F7  ISC zpx 6
    { OP_SED,   MODE_IMP,  }, // F8  SED 2
    { OP_SBC,   MODE_ABSY, }, // F9  SBC aby 4*
    { OP_NOP,   MODE_IMP,  }, // FA  NOP 2
    { OP_ISB,   MODE_ABSY, }, // FB  ISC aby 7
    { OP_NOP,   MODE_ABSX, }, // FC  NOP abx 4*
    { OP_SBC,   MODE_ABSX, }, // FD  SBC abx 4*
    { OP_INC,   MODE_ABSX, }, // FE  INC abx 7
    { OP_ISB,   MODE_ABSX, }, // FF  ISC abx 7
};
