#pragma once

#include <cstdint>
#include "hardware.hpp"
#include "bus.hpp"

enum CpuOp {
    OP_ADC, OP_AND, OP_ASL, OP_BCC, OP_BCS, OP_BEQ, OP_BIT, OP_BMI, OP_BNE,
    OP_BPL, OP_BRK, OP_BVC, OP_BVS, OP_CLC, OP_CLD, OP_CLI, OP_CLV, OP_CMP,
    OP_CPX, OP_CPY, OP_DEC, OP_DEX, OP_DEY, OP_EOR, OP_INC, OP_INX, OP_INY,
    OP_JMP, OP_JSR, OP_LDA, OP_LDX, OP_LDY, OP_LSR, OP_NOP, OP_ORA, OP_PHA,
    OP_PHP, OP_PLA, OP_PLP, OP_ROL, OP_ROR, OP_RTI, OP_RTS, OP_SBC, OP_SEC,
    OP_SED, OP_SEI, OP_STA, OP_STX, OP_STY, OP_TAX, OP_TAY, OP_TSX, OP_TXA,
    OP_TXS, OP_TYA,
    OP_SLO, OP_RLA, OP_SRE, OP_RRA, OP_SAX, OP_LAX, OP_DCP, OP_ISB,
    OP_ANC, OP_ALR, OP_ARR, OP_ANE, OP_LXA, OP_SBX, OP_LAS, OP_SHA,
    OP_SHX, OP_SHY, OP_SHS, OP_JAM
};

enum CpuMode {
    MODE_IMP, MODE_ACC, MODE_IMM, MODE_ZP, MODE_ZPX, MODE_ZPY, MODE_ABS,
    MODE_ABSX, MODE_ABSY, MODE_IND, MODE_IZX, MODE_INDY, MODE_REL
};

struct OpcodeInfo {
    CpuOp op;
    CpuMode mode;
};

enum CpuCategory {
    CAT_READ, CAT_WRITE, CAT_RMW
};

enum CpuCycleOp {
    COP_NONE, COP_FETCH,
    COP_IMM_READ, COP_IMPLIED,
    COP_ZP_ADDR, COP_ZP_IDX_DUMMY,
    COP_ABS_LO, COP_ABS_HI, COP_ABS_HI_IDX,
    COP_IDX_WRONG_READ, COP_IDX_FIX,
    COP_ZP_PTR_ADDR, COP_IZX_DUMMY, COP_IZX_LO, COP_IZX_HI,
    COP_INDY_LO, COP_INDY_HI,
    COP_READ_EXEC, COP_WRITE_STORE,
    COP_RMW_READ, COP_RMW_WRITE_OLD, COP_RMW_WRITE_NEW,
    COP_BRANCH_OPERAND, COP_BRANCH_TAKEN, COP_BRANCH_FIX,
    COP_JMP_LO, COP_JMP_HI, COP_IND_LO, COP_IND_HI,
    COP_IND_READ_LO, COP_IND_READ_HI,
    COP_JSR_LO, COP_JSR_DUMMY, COP_JSR_PUSH_HI, COP_JSR_PUSH_LO, COP_JSR_HI,
    COP_DUMMY_READ_PC,
    COP_PUSH_A, COP_PUSH_PHP, COP_PULL_DUMMY, COP_PULL_A, COP_PULL_P,
    COP_RTS_PULL_LO, COP_RTS_PULL_HI, COP_RTS_INC,
    COP_RTI_PULL_P, COP_RTI_PULL_LO, COP_RTI_PULL_HI,
    COP_BRK_PAD, COP_PUSH_PCH, COP_PUSH_PCL, COP_PUSH_P_BRK,
    COP_PUSH_P_HW, COP_VECTOR_LO, COP_VECTOR_HI,
    COP_INT_READ, COP_RESET_STACK,
    COP_RESET_VECTOR_LO, COP_RESET_VECTOR_HI
};

class Cpu6502 : public Hardware {
public:
    Cpu6502();
    void setBus(Bus *newBus);
    void reset();
    void setNmi(bool asserted);
    void setIrq(bool asserted);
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
    bool irqLine;
    bool nmiLine;
    bool prevNmiLine;
    bool nmiPending;
    bool pendingInterrupt;
    bool jammed;
    bool pollingDisabled;
    bool suppressPollThisCycle;
    bool lastCycleWrite;
    bool inInterruptSequence;
    CpuOp currentOp;
    CpuMode currentMode;
    CpuCategory category;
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
    void pushOp(CpuCycleOp op);
    void pushAccessOps();
    void pushIndexedReadFix();
    void decodeOpcode(uint8_t opcode);
    void buildAddressing(CpuMode mode);
    void finishIndexedAddress(uint8_t hi, uint8_t index);
    void executeCycle(CpuCycleOp op);
    void executeImplied();
    void applyReadOp(CpuOp op, uint8_t value);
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
    void sampleInputs();
    void pollInterrupts();
    void startInterruptSequence();
    void startResetSequence();
    void finishCycle();
};
