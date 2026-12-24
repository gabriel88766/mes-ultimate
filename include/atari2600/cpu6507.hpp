#pragma once

#include <cstdint>
#include "hardware.hpp"
#include "bus.hpp"

enum Cpu6507Op {
    OP6507_ADC, OP6507_AND, OP6507_ASL, OP6507_BCC, OP6507_BCS, OP6507_BEQ, OP6507_BIT, OP6507_BMI, OP6507_BNE,
    OP6507_BPL, OP6507_BRK, OP6507_BVC, OP6507_BVS, OP6507_CLC, OP6507_CLD, OP6507_CLI, OP6507_CLV, OP6507_CMP,
    OP6507_CPX, OP6507_CPY, OP6507_DEC, OP6507_DEX, OP6507_DEY, OP6507_EOR, OP6507_INC, OP6507_INX, OP6507_INY,
    OP6507_JMP, OP6507_JSR, OP6507_LDA, OP6507_LDX, OP6507_LDY, OP6507_LSR, OP6507_NOP, OP6507_ORA, OP6507_PHA,
    OP6507_PHP, OP6507_PLA, OP6507_PLP, OP6507_ROL, OP6507_ROR, OP6507_RTI, OP6507_RTS, OP6507_SBC, OP6507_SEC,
    OP6507_SED, OP6507_SEI, OP6507_STA, OP6507_STX, OP6507_STY, OP6507_TAX, OP6507_TAY, OP6507_TSX, OP6507_TXA,
    OP6507_TXS, OP6507_TYA,
    OP6507_SLO, OP6507_RLA, OP6507_SRE, OP6507_RRA, OP6507_SAX, OP6507_LAX, OP6507_DCP, OP6507_ISB,
    OP6507_ANC, OP6507_ALR, OP6507_ARR, OP6507_ANE, OP6507_LXA, OP6507_SBX, OP6507_LAS, OP6507_SHA,
    OP6507_SHX, OP6507_SHY, OP6507_SHS, OP6507_JAM
};

enum Cpu6507Mode {
    MODE6507_IMP, MODE6507_ACC, MODE6507_IMM, MODE6507_ZP, MODE6507_ZPX, MODE6507_ZPY, MODE6507_ABS,
    MODE6507_ABSX, MODE6507_ABSY, MODE6507_IND, MODE6507_IZX, MODE6507_INDY, MODE6507_REL
};

struct Cpu6507OpcodeInfo {
    Cpu6507Op op;
    Cpu6507Mode mode;
};

enum Cpu6507Category {
    CAT6507_READ, CAT6507_WRITE, CAT6507_RMW
};

enum Cpu6507CycleOp {
    COP6507_NONE, COP6507_FETCH,
    COP6507_IMM_READ, COP6507_IMPLIED,
    COP6507_ZP_ADDR, COP6507_ZP_IDX_DUMMY,
    COP6507_ABS_LO, COP6507_ABS_HI, COP6507_ABS_HI_IDX,
    COP6507_IDX_WRONG_READ, COP6507_IDX_FIX,
    COP6507_ZP_PTR_ADDR, COP6507_IZX_DUMMY, COP6507_IZX_LO, COP6507_IZX_HI,
    COP6507_INDY_LO, COP6507_INDY_HI,
    COP6507_READ_EXEC, COP6507_WRITE_STORE,
    COP6507_RMW_READ, COP6507_RMW_WRITE_OLD, COP6507_RMW_WRITE_NEW,
    COP6507_BRANCH_OPERAND, COP6507_BRANCH_TAKEN, COP6507_BRANCH_FIX,
    COP6507_JMP_LO, COP6507_JMP_HI, COP6507_IND_LO, COP6507_IND_HI,
    COP6507_IND_READ_LO, COP6507_IND_READ_HI,
    COP6507_JSR_LO, COP6507_JSR_DUMMY, COP6507_JSR_PUSH_HI, COP6507_JSR_PUSH_LO, COP6507_JSR_HI,
    COP6507_DUMMY_READ_PC,
    COP6507_PUSH_A, COP6507_PUSH_PHP, COP6507_PULL_DUMMY, COP6507_PULL_A, COP6507_PULL_P,
    COP6507_RTS_PULL_LO, COP6507_RTS_PULL_HI, COP6507_RTS_INC,
    COP6507_RTI_PULL_P, COP6507_RTI_PULL_LO, COP6507_RTI_PULL_HI,
    COP6507_BRK_PAD, COP6507_PUSH_PCH, COP6507_PUSH_PCL, COP6507_PUSH_P_BRK,
    COP6507_PUSH_P_HW, COP6507_VECTOR_LO, COP6507_VECTOR_HI,
    COP6507_INT_READ, COP6507_RESET_STACK,
    COP6507_RESET_VECTOR_LO, COP6507_RESET_VECTOR_HI
};

class Cpu6507 : public Hardware {
public:
    Cpu6507();
    void setBus(Bus *newBus);
    void reset();
    void setRdy(bool ready);
    void setDecimalEnabled(bool enabled);
    uint64_t getCycleCount() const;
    bool isJammed() const;
    bool isAtInstructionBoundary() const;
    bool wasLastCycleWrite() const;
    uint8_t getA() const;
    uint8_t getX() const;
    uint8_t getY() const;
    uint8_t getS() const;
    uint8_t getP() const;
    uint16_t getPC() const;
    void setPC(uint16_t value);
    void setA(uint8_t value);
    void setX(uint8_t value);
    void setY(uint8_t value);
    void setS(uint8_t value);
    void setP(uint8_t value);
protected:
    void leadingEdge();
    void fallingEdge();
private:
    Bus *bus;
    uint8_t a;
    uint8_t x;
    uint8_t y;
    uint8_t s;
    uint8_t p;
    uint16_t pc;
    uint64_t cycleCount;
    bool rdyLine;
    bool decimalEnabled;
    bool jammed;
    bool lastCycleWrite;
    Cpu6507Op currentOp;
    Cpu6507Mode currentMode;
    Cpu6507Category category;
    uint8_t ops[16];
    int head;
    int tail;
    uint16_t addr;
    uint16_t addrCorrect;
    uint8_t ptr;
    uint8_t tempLo;
    uint8_t tempHi;
    uint8_t tempData;
    uint8_t baseHi;
    uint8_t rmwNewValue;
    uint16_t vectorBase;
    bool pageCross;
    bool branchTaken;
    bool isBrk;
    uint8_t busRead(uint16_t address);
    void busWrite(uint16_t address, uint8_t value);
    void pushOp(Cpu6507CycleOp op);
    void pushAccessOps();
    void pushIndexedReadFix();
    void decodeOpcode(uint8_t opcode);
    void buildAddressing(Cpu6507Mode mode);
    void finishIndexedAddress(uint8_t hi, uint8_t index);
    void executeCycle(Cpu6507CycleOp op);
    void executeImplied();
    void applyReadOp(Cpu6507Op op, uint8_t value);
    void doADC(uint8_t value);
    void doSBC(uint8_t value);
    void compareOp(uint8_t regValue, uint8_t value);
    void setFlag(uint8_t flag, bool value);
    void setZN(uint8_t value);
    uint8_t aslValue(uint8_t value);
    uint8_t lsrValue(uint8_t value);
    uint8_t rolValue(uint8_t value);
    uint8_t rorValue(uint8_t value);
    uint8_t rmwCompute(uint8_t oldValue);
    uint8_t storeValue();
    bool nextOpIsWrite() const;
    void startResetSequence();
    void finishCycle();
};
