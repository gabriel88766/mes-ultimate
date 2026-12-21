#include "cpu6502.hpp"

static const uint8_t FLAG_C = 0x01;
static const uint8_t FLAG_Z = 0x02;
static const uint8_t FLAG_I = 0x04;
static const uint8_t FLAG_D = 0x08;
static const uint8_t FLAG_B = 0x10;
static const uint8_t FLAG_U = 0x20;
static const uint8_t FLAG_V = 0x40;
static const uint8_t FLAG_N = 0x80;

#include "cpu6502_opcodes.inc"

static CpuCategory categoryForOp(CpuOp op) {
    switch (op) {
        case OP_STA:
        case OP_STX:
        case OP_STY:
        case OP_SAX:
        case OP_SHA:
        case OP_SHX:
        case OP_SHY:
        case OP_SHS:
            return CAT_WRITE;
        case OP_ASL:
        case OP_LSR:
        case OP_ROL:
        case OP_ROR:
        case OP_INC:
        case OP_DEC:
        case OP_SLO:
        case OP_RLA:
        case OP_SRE:
        case OP_RRA:
        case OP_DCP:
        case OP_ISB:
            return CAT_RMW;
        default:
            return CAT_READ;
    }
}

Cpu6502::Cpu6502() {
    bus = 0;
    a = 0;
    x = 0;
    y = 0;
    s = 0;
    p = FLAG_U | FLAG_I;
    pc = 0;
    cycleCount = 0;
    rdyLine = true;
    decimalEnabled = true;
    irqLine = false;
    nmiLine = false;
    prevNmiLine = false;
    nmiPending = false;
    pendingInterrupt = false;
    jammed = false;
    pollingDisabled = false;
    suppressPollThisCycle = false;
    lastCycleWrite = false;
    inInterruptSequence = false;
    currentOp = OP_NOP;
    currentMode = MODE_IMP;
    category = CAT_READ;
    head = 0;
    tail = 0;
    addr = 0;
    addrCorrect = 0;
    ptr = 0;
    tempLo = 0;
    tempHi = 0;
    tempData = 0;
    baseHi = 0;
    rmwNewValue = 0;
    vectorBase = 0;
    pageCross = false;
    branchTaken = false;
    isBrk = false;
    reset();
}

void Cpu6502::setBus(Bus *newBus) {
    bus = newBus;
}

void Cpu6502::setNmi(bool asserted) {
    nmiLine = asserted;
}

void Cpu6502::setIrq(bool asserted) {
    irqLine = asserted;
}

void Cpu6502::setRdy(bool ready) {
    rdyLine = ready;
}

void Cpu6502::setDecimalEnabled(bool enabled) {
    decimalEnabled = enabled;
}

uint64_t Cpu6502::getCycleCount() const {
    return cycleCount;
}

bool Cpu6502::nextOpIsWrite() const {
    if (head >= tail) {
        return false;
    }
    CpuCycleOp op = static_cast<CpuCycleOp>(ops[head]);
    switch (op) {
        case COP_WRITE_STORE:
        case COP_RMW_WRITE_OLD:
        case COP_RMW_WRITE_NEW:
        case COP_JSR_PUSH_HI:
        case COP_JSR_PUSH_LO:
        case COP_PUSH_A:
        case COP_PUSH_PHP:
        case COP_PUSH_PCH:
        case COP_PUSH_PCL:
        case COP_PUSH_P_BRK:
        case COP_PUSH_P_HW:
            return true;
        default:
            return false;
    }
}

bool Cpu6502::isJammed() const {
    return jammed;
}

bool Cpu6502::isAtInstructionBoundary() const {
    return !jammed && head < tail && ops[head] == COP_FETCH;
}

bool Cpu6502::wasLastCycleWrite() const {
    return lastCycleWrite;
}

uint8_t Cpu6502::getA() const { return a; }
uint8_t Cpu6502::getX() const { return x; }
uint8_t Cpu6502::getY() const { return y; }
uint8_t Cpu6502::getS() const { return s; }
uint8_t Cpu6502::getP() const { return p; }
uint16_t Cpu6502::getPC() const { return pc; }

void Cpu6502::setPC(uint16_t value) { pc = value; }
void Cpu6502::setA(uint8_t value) { a = value; }
void Cpu6502::setX(uint8_t value) { x = value; }
void Cpu6502::setY(uint8_t value) { y = value; }
void Cpu6502::setS(uint8_t value) { s = value; }

void Cpu6502::setP(uint8_t value) {
    p = (uint8_t)((value & (FLAG_N | FLAG_V | FLAG_D | FLAG_I | FLAG_Z | FLAG_C)) | FLAG_U);
}

uint8_t Cpu6502::busRead(uint16_t address) {
    if (bus == 0) {
        return 0xFF;
    }
    return bus->read(address);
}

void Cpu6502::busWrite(uint16_t address, uint8_t value) {
    if (bus != 0) {
        bus->write(address, value);
    }
}

void Cpu6502::leadingEdge() {
}

void Cpu6502::fallingEdge() {
    cycleCount++;
    lastCycleWrite = false;
    if (jammed) {
        return;
    }
    if (head == tail) {
        head = 0;
        tail = 0;
        pushOp(COP_FETCH);
    }
    bool writeCycle = nextOpIsWrite();
    lastCycleWrite = writeCycle;
    if (!rdyLine && !writeCycle) {
        sampleInputs();
        return;
    }
    CpuCycleOp op = static_cast<CpuCycleOp>(ops[head++]);
    suppressPollThisCycle = false;
    executeCycle(op);
    finishCycle();
}

void Cpu6502::pushOp(CpuCycleOp op) {
    if (tail < 16) {
        ops[tail++] = static_cast<uint8_t>(op);
    }
}

void Cpu6502::reset() {
    jammed = false;
    head = 0;
    tail = 0;
    inInterruptSequence = false;
    pollingDisabled = false;
    pendingInterrupt = false;
    nmiPending = false;
    prevNmiLine = nmiLine;
    startResetSequence();
}

void Cpu6502::startResetSequence() {
    head = 0;
    tail = 0;
    pollingDisabled = true;
    pushOp(COP_INT_READ);
    pushOp(COP_INT_READ);
    pushOp(COP_RESET_STACK);
    pushOp(COP_RESET_STACK);
    pushOp(COP_RESET_STACK);
    pushOp(COP_RESET_VECTOR_LO);
    pushOp(COP_RESET_VECTOR_HI);
}

void Cpu6502::startInterruptSequence() {
    inInterruptSequence = true;
    pollingDisabled = true;
    pushOp(COP_INT_READ);
    pushOp(COP_INT_READ);
    pushOp(COP_PUSH_PCH);
    pushOp(COP_PUSH_PCL);
    pushOp(COP_PUSH_P_HW);
    pushOp(COP_VECTOR_LO);
    pushOp(COP_VECTOR_HI);
}

void Cpu6502::sampleInputs() {
    if (nmiLine && !prevNmiLine) {
        nmiPending = true;
    }
    prevNmiLine = nmiLine;
}

void Cpu6502::pollInterrupts() {
    if (nmiPending) {
        pendingInterrupt = true;
        return;
    }
    if (irqLine && (p & FLAG_I) == 0) {
        pendingInterrupt = true;
    }
}

void Cpu6502::finishCycle() {
    if (jammed) {
        return;
    }
    sampleInputs();
    if (!pollingDisabled && !suppressPollThisCycle && (tail - head) == 1) {
        pollInterrupts();
    }
    if (head == tail) {
        head = 0;
        tail = 0;
        inInterruptSequence = false;
        pollingDisabled = false;
        if (pendingInterrupt) {
            pendingInterrupt = false;
            startInterruptSequence();
        } else {
            pushOp(COP_FETCH);
        }
    }
}

void Cpu6502::setFlag(uint8_t flag, bool value) {
    if (value) {
        p = (uint8_t)(p | flag);
    } else {
        p = (uint8_t)(p & (uint8_t)~flag);
    }
}

void Cpu6502::setZN(uint8_t value) {
    p = (uint8_t)((p & (uint8_t)~(FLAG_Z | FLAG_N)) | (value == 0 ? FLAG_Z : 0) | (value & FLAG_N));
}

uint8_t Cpu6502::aslValue(uint8_t value) {
    setFlag(FLAG_C, (value & 0x80) != 0);
    uint8_t result = (uint8_t)(value << 1);
    setZN(result);
    return result;
}

uint8_t Cpu6502::lsrValue(uint8_t value) {
    setFlag(FLAG_C, (value & 0x01) != 0);
    uint8_t result = (uint8_t)(value >> 1);
    setZN(result);
    return result;
}

uint8_t Cpu6502::rolValue(uint8_t value) {
    uint8_t carry = (p & FLAG_C) ? 1 : 0;
    setFlag(FLAG_C, (value & 0x80) != 0);
    uint8_t result = (uint8_t)((value << 1) | carry);
    setZN(result);
    return result;
}

uint8_t Cpu6502::rorValue(uint8_t value) {
    uint8_t carry = (p & FLAG_C) ? 0x80 : 0;
    setFlag(FLAG_C, (value & 0x01) != 0);
    uint8_t result = (uint8_t)((value >> 1) | carry);
    setZN(result);
    return result;
}

void Cpu6502::compareOp(uint8_t regValue, uint8_t value) {
    setFlag(FLAG_C, regValue >= value);
    setZN((uint8_t)(regValue - value));
}

void Cpu6502::doADC(uint8_t value) {
    if (!decimalEnabled || (p & FLAG_D) == 0) {
        uint8_t carry = (p & FLAG_C) ? 1 : 0;
        uint16_t sum = (uint16_t)a + (uint16_t)value + carry;
        uint8_t result = (uint8_t)(sum & 0xFF);
        setFlag(FLAG_C, sum > 0xFF);
        setFlag(FLAG_V, (((uint8_t)(~(a ^ value)) & (uint8_t)(a ^ result)) & 0x80) != 0);
        setZN(result);
        a = result;
        return;
    }
    int carry = (p & FLAG_C) ? 1 : 0;
    int al = (a & 0x0F) + (value & 0x0F) + carry;
    int ah = (a >> 4) + (value >> 4);
    uint8_t binary = (uint8_t)(a + value + carry);
    if (al > 9) {
        al += 6;
        ah += 1;
    }
    uint8_t intermediate = (uint8_t)(ah << 4);
    bool negative = (intermediate & 0x80) != 0;
    bool overflow = (((uint8_t)(intermediate ^ a) & (uint8_t)(~(a ^ value))) & 0x80) != 0;
    if (ah > 9) {
        ah += 6;
    }
    bool carryOut = ah > 15;
    a = (uint8_t)(((ah << 4) | (al & 0x0F)) & 0xFF);
    setFlag(FLAG_C, carryOut);
    setFlag(FLAG_Z, binary == 0);
    setFlag(FLAG_N, negative);
    setFlag(FLAG_V, overflow);
}

void Cpu6502::doSBC(uint8_t value) {
    int borrow = (p & FLAG_C) ? 0 : 1;
    int diff = (int)a - (int)value - borrow;
    uint8_t binary = (uint8_t)(diff & 0xFF);
    setFlag(FLAG_C, diff >= 0);
    setFlag(FLAG_Z, binary == 0);
    setFlag(FLAG_N, (binary & 0x80) != 0);
    setFlag(FLAG_V, (((a ^ value) & (a ^ binary)) & 0x80) != 0);
    if (!decimalEnabled || (p & FLAG_D) == 0) {
        a = binary;
        return;
    }
    int al = (a & 0x0F) - (value & 0x0F) - borrow;
    int ah = (a >> 4) - (value >> 4);
    if (al < 0) {
        al -= 6;
        ah -= 1;
    }
    if (ah < 0) {
        ah -= 6;
    }
    a = (uint8_t)(((ah & 0x0F) << 4) | (al & 0x0F));
}

void Cpu6502::applyReadOp(CpuOp op, uint8_t value) {
    switch (op) {
        case OP_LDA:
            a = value;
            setZN(a);
            break;
        case OP_LDX:
            x = value;
            setZN(x);
            break;
        case OP_LDY:
            y = value;
            setZN(y);
            break;
        case OP_LAX:
            a = value;
            x = value;
            setZN(value);
            break;
        case OP_LAS:
            value = (uint8_t)(value & s);
            a = value;
            x = value;
            s = value;
            setZN(value);
            break;
        case OP_AND:
            a = (uint8_t)(a & value);
            setZN(a);
            break;
        case OP_ORA:
            a = (uint8_t)(a | value);
            setZN(a);
            break;
        case OP_EOR:
            a = (uint8_t)(a ^ value);
            setZN(a);
            break;
        case OP_ADC:
            doADC(value);
            break;
        case OP_SBC:
            doSBC(value);
            break;
        case OP_CMP:
            compareOp(a, value);
            break;
        case OP_CPX:
            compareOp(x, value);
            break;
        case OP_CPY:
            compareOp(y, value);
            break;
        case OP_BIT:
            setFlag(FLAG_N, (value & 0x80) != 0);
            setFlag(FLAG_V, (value & 0x40) != 0);
            setFlag(FLAG_Z, (a & value) == 0);
            break;
        case OP_ANC:
            a = (uint8_t)(a & value);
            setZN(a);
            setFlag(FLAG_C, (a & 0x80) != 0);
            break;
        case OP_ALR:
            a = (uint8_t)(a & value);
            setFlag(FLAG_C, (a & 0x01) != 0);
            a = (uint8_t)(a >> 1);
            setZN(a);
            break;
        case OP_ARR: {
            uint8_t t = (uint8_t)(a & value);
            if ((p & FLAG_D) == 0) {
                uint8_t carry = (p & FLAG_C) ? 0x80 : 0;
                uint8_t result = (uint8_t)((t >> 1) | carry);
                a = result;
                setZN(result);
                setFlag(FLAG_C, (result & 0x40) != 0);
                setFlag(FLAG_V, (((result >> 6) ^ (result >> 5)) & 1) != 0);
            } else {
                uint8_t carryIn = (p & FLAG_C) ? 1 : 0;
                uint8_t result = (uint8_t)((t >> 1) | (carryIn << 7));
                setFlag(FLAG_N, carryIn != 0);
                setFlag(FLAG_Z, result == 0);
                setFlag(FLAG_V, (((t ^ result) & 0x40) != 0));
                uint8_t al = (uint8_t)(t & 0x0F);
                if (al + (al & 1) > 5) {
                    result = (uint8_t)((result & 0xF0) | ((result + 6) & 0x0F));
                }
                uint8_t ah = (uint8_t)(t >> 4);
                if (ah + (ah & 1) > 5) {
                    result = (uint8_t)((result + 0x60) & 0xFF);
                    setFlag(FLAG_C, true);
                } else {
                    setFlag(FLAG_C, false);
                }
                a = result;
            }
            break;
        }
        case OP_ANE:
            a = (uint8_t)((a | 0xEE) & x & value);
            setZN(a);
            break;
        case OP_LXA:
            a = (uint8_t)((a | 0xEE) & value);
            x = a;
            setZN(a);
            break;
        case OP_SBX: {
            uint8_t base = (uint8_t)(a & x);
            setFlag(FLAG_C, base >= value);
            x = (uint8_t)(base - value);
            setZN(x);
            break;
        }
        case OP_NOP:
        default:
            break;
    }
}

void Cpu6502::executeImplied() {
    switch (currentOp) {
        case OP_ASL:
            a = aslValue(a);
            break;
        case OP_LSR:
            a = lsrValue(a);
            break;
        case OP_ROL:
            a = rolValue(a);
            break;
        case OP_ROR:
            a = rorValue(a);
            break;
        case OP_TAX:
            x = a;
            setZN(x);
            break;
        case OP_TAY:
            y = a;
            setZN(y);
            break;
        case OP_TXA:
            a = x;
            setZN(a);
            break;
        case OP_TYA:
            a = y;
            setZN(a);
            break;
        case OP_TSX:
            x = s;
            setZN(x);
            break;
        case OP_TXS:
            s = x;
            break;
        case OP_INX:
            x = (uint8_t)(x + 1);
            setZN(x);
            break;
        case OP_INY:
            y = (uint8_t)(y + 1);
            setZN(y);
            break;
        case OP_DEX:
            x = (uint8_t)(x - 1);
            setZN(x);
            break;
        case OP_DEY:
            y = (uint8_t)(y - 1);
            setZN(y);
            break;
        case OP_CLC:
            setFlag(FLAG_C, false);
            break;
        case OP_SEC:
            setFlag(FLAG_C, true);
            break;
        case OP_CLI:
            setFlag(FLAG_I, false);
            break;
        case OP_SEI:
            setFlag(FLAG_I, true);
            break;
        case OP_CLV:
            setFlag(FLAG_V, false);
            break;
        case OP_CLD:
            setFlag(FLAG_D, false);
            break;
        case OP_SED:
            setFlag(FLAG_D, true);
            break;
        case OP_NOP:
        default:
            break;
    }
}

uint8_t Cpu6502::rmwCompute(uint8_t oldValue) {
    uint8_t result = oldValue;
    switch (currentOp) {
        case OP_ASL:
            result = aslValue(oldValue);
            break;
        case OP_LSR:
            result = lsrValue(oldValue);
            break;
        case OP_ROL:
            result = rolValue(oldValue);
            break;
        case OP_ROR:
            result = rorValue(oldValue);
            break;
        case OP_INC:
            result = (uint8_t)(oldValue + 1);
            setZN(result);
            break;
        case OP_DEC:
            result = (uint8_t)(oldValue - 1);
            setZN(result);
            break;
        case OP_SLO:
            result = aslValue(oldValue);
            a = (uint8_t)(a | result);
            setZN(a);
            break;
        case OP_RLA:
            result = rolValue(oldValue);
            a = (uint8_t)(a & result);
            setZN(a);
            break;
        case OP_SRE:
            result = lsrValue(oldValue);
            a = (uint8_t)(a ^ result);
            setZN(a);
            break;
        case OP_RRA:
            result = rorValue(oldValue);
            doADC(result);
            break;
        case OP_DCP:
            result = (uint8_t)(oldValue - 1);
            compareOp(a, result);
            break;
        case OP_ISB:
            result = (uint8_t)(oldValue + 1);
            doSBC(result);
            break;
        default:
            break;
    }
    return result;
}

uint8_t Cpu6502::storeValue() {
    uint8_t value = a;
    switch (currentOp) {
        case OP_STA:
            return a;
        case OP_STX:
            return x;
        case OP_STY:
            return y;
        case OP_SAX:
            return (uint8_t)(a & x);
        case OP_SHA:
            value = (uint8_t)(a & x & (uint8_t)(baseHi + 1));
            if (pageCross) {
                addr = (uint16_t)(((uint16_t)value << 8) | (addr & 0x00FF));
            }
            return value;
        case OP_SHX:
            value = (uint8_t)(x & (uint8_t)(baseHi + 1));
            if (pageCross) {
                addr = (uint16_t)(((uint16_t)value << 8) | (addr & 0x00FF));
            }
            return value;
        case OP_SHY:
            value = (uint8_t)(y & (uint8_t)(baseHi + 1));
            if (pageCross) {
                addr = (uint16_t)(((uint16_t)value << 8) | (addr & 0x00FF));
            }
            return value;
        case OP_SHS:
            s = (uint8_t)(a & x);
            value = (uint8_t)(s & (uint8_t)(baseHi + 1));
            if (pageCross) {
                addr = (uint16_t)(((uint16_t)value << 8) | (addr & 0x00FF));
            }
            return value;
        default:
            return 0;
    }
}

void Cpu6502::pushAccessOps() {
    if (category == CAT_READ) {
        pushOp(COP_READ_EXEC);
    } else if (category == CAT_WRITE) {
        pushOp(COP_WRITE_STORE);
    } else {
        pushOp(COP_RMW_READ);
        pushOp(COP_RMW_WRITE_OLD);
        pushOp(COP_RMW_WRITE_NEW);
    }
}

void Cpu6502::pushIndexedReadFix() {
    if (category == CAT_READ && pageCross) {
        pushOp(COP_IDX_FIX);
    }
}

void Cpu6502::finishIndexedAddress(uint8_t hi, uint8_t index) {
    uint8_t lo = (uint8_t)(addr & 0xFF);
    baseHi = hi;
    uint16_t sum = (uint16_t)lo + (uint16_t)index;
    uint8_t newLo = (uint8_t)(sum & 0xFF);
    pageCross = sum > 0xFF;
    addr = (uint16_t)(((uint16_t)hi << 8) | newLo);
    addrCorrect = (uint16_t)(((uint16_t)((hi + (pageCross ? 1 : 0)) & 0xFF) << 8) | newLo);
    pushIndexedReadFix();
}

void Cpu6502::buildAddressing(CpuMode mode) {
    switch (mode) {
        case MODE_IMM:
            pushOp(COP_IMM_READ);
            break;
        case MODE_IMP:
        case MODE_ACC:
            pushOp(COP_IMPLIED);
            break;
        case MODE_ZP:
            pushOp(COP_ZP_ADDR);
            pushAccessOps();
            break;
        case MODE_ZPX:
        case MODE_ZPY:
            pushOp(COP_ZP_ADDR);
            pushOp(COP_ZP_IDX_DUMMY);
            pushAccessOps();
            break;
        case MODE_ABS:
            pushOp(COP_ABS_LO);
            pushOp(COP_ABS_HI);
            pushAccessOps();
            break;
        case MODE_ABSX:
        case MODE_ABSY:
            pushOp(COP_ABS_LO);
            pushOp(COP_ABS_HI_IDX);
            pushOp(COP_IDX_WRONG_READ);
            if (category == CAT_WRITE) {
                pushOp(COP_WRITE_STORE);
            } else if (category == CAT_RMW) {
                pushOp(COP_RMW_READ);
                pushOp(COP_RMW_WRITE_OLD);
                pushOp(COP_RMW_WRITE_NEW);
            }
            break;
        case MODE_IZX:
            pushOp(COP_ZP_PTR_ADDR);
            pushOp(COP_IZX_DUMMY);
            pushOp(COP_IZX_LO);
            pushOp(COP_IZX_HI);
            pushAccessOps();
            break;
        case MODE_INDY:
            pushOp(COP_ZP_PTR_ADDR);
            pushOp(COP_INDY_LO);
            pushOp(COP_INDY_HI);
            pushOp(COP_IDX_WRONG_READ);
            if (category == CAT_WRITE) {
                pushOp(COP_WRITE_STORE);
            } else if (category == CAT_RMW) {
                pushOp(COP_RMW_READ);
                pushOp(COP_RMW_WRITE_OLD);
                pushOp(COP_RMW_WRITE_NEW);
            }
            break;
        default:
            break;
    }
}

void Cpu6502::decodeOpcode(uint8_t opcode) {
    const OpcodeInfo &info = OPCODE_TABLE[opcode];
    currentOp = info.op;
    currentMode = info.mode;
    pageCross = false;
    branchTaken = false;
    isBrk = false;

    if (currentOp == OP_JAM) {
        jammed = true;
        return;
    }
    if (currentOp == OP_BRK) {
        isBrk = true;
        pollingDisabled = true;
        pushOp(COP_BRK_PAD);
        pushOp(COP_PUSH_PCH);
        pushOp(COP_PUSH_PCL);
        pushOp(COP_PUSH_P_BRK);
        pushOp(COP_VECTOR_LO);
        pushOp(COP_VECTOR_HI);
        return;
    }
    if (currentOp == OP_JSR) {
        pushOp(COP_JSR_LO);
        pushOp(COP_JSR_DUMMY);
        pushOp(COP_JSR_PUSH_HI);
        pushOp(COP_JSR_PUSH_LO);
        pushOp(COP_JSR_HI);
        return;
    }
    if (currentOp == OP_RTS) {
        pushOp(COP_DUMMY_READ_PC);
        pushOp(COP_PULL_DUMMY);
        pushOp(COP_RTS_PULL_LO);
        pushOp(COP_RTS_PULL_HI);
        pushOp(COP_RTS_INC);
        return;
    }
    if (currentOp == OP_RTI) {
        pushOp(COP_DUMMY_READ_PC);
        pushOp(COP_PULL_DUMMY);
        pushOp(COP_RTI_PULL_P);
        pushOp(COP_RTI_PULL_LO);
        pushOp(COP_RTI_PULL_HI);
        return;
    }
    if (currentOp == OP_PHA) {
        pushOp(COP_DUMMY_READ_PC);
        pushOp(COP_PUSH_A);
        return;
    }
    if (currentOp == OP_PHP) {
        pushOp(COP_DUMMY_READ_PC);
        pushOp(COP_PUSH_PHP);
        return;
    }
    if (currentOp == OP_PLA) {
        pushOp(COP_DUMMY_READ_PC);
        pushOp(COP_PULL_DUMMY);
        pushOp(COP_PULL_A);
        return;
    }
    if (currentOp == OP_PLP) {
        pushOp(COP_DUMMY_READ_PC);
        pushOp(COP_PULL_DUMMY);
        pushOp(COP_PULL_P);
        return;
    }
    if (currentOp == OP_JMP) {
        if (info.mode == MODE_ABS) {
            pushOp(COP_JMP_LO);
            pushOp(COP_JMP_HI);
        } else {
            pushOp(COP_IND_LO);
            pushOp(COP_IND_HI);
            pushOp(COP_IND_READ_LO);
            pushOp(COP_IND_READ_HI);
        }
        return;
    }
    if (info.mode == MODE_REL) {
        pushOp(COP_BRANCH_OPERAND);
        return;
    }
    category = categoryForOp(currentOp);
    buildAddressing(info.mode);
}

void Cpu6502::executeCycle(CpuCycleOp op) {
    switch (op) {
        case COP_FETCH: {
            uint8_t opcode = busRead(pc);
            pc = (uint16_t)(pc + 1);
            decodeOpcode(opcode);
            break;
        }
        case COP_IMM_READ:
            tempData = busRead(pc);
            pc = (uint16_t)(pc + 1);
            applyReadOp(currentOp, tempData);
            break;
        case COP_IMPLIED:
            busRead(pc);
            executeImplied();
            break;
        case COP_ZP_ADDR:
            addr = (uint16_t)busRead(pc);
            pc = (uint16_t)(pc + 1);
            break;
        case COP_ZP_IDX_DUMMY: {
            busRead(addr);
            uint8_t index = (currentMode == MODE_ZPX) ? x : y;
            addr = (uint16_t)(((addr & 0xFF) + index) & 0xFF);
            break;
        }
        case COP_ABS_LO:
            addr = (uint16_t)busRead(pc);
            pc = (uint16_t)(pc + 1);
            break;
        case COP_ABS_HI: {
            uint8_t hi = busRead(pc);
            pc = (uint16_t)(pc + 1);
            addr = (uint16_t)(((uint16_t)hi << 8) | (addr & 0x00FF));
            break;
        }
        case COP_ABS_HI_IDX: {
            uint8_t hi = busRead(pc);
            pc = (uint16_t)(pc + 1);
            uint8_t index = (currentMode == MODE_ABSX) ? x : y;
            finishIndexedAddress(hi, index);
            break;
        }
        case COP_IDX_WRONG_READ: {
            uint8_t value = busRead(addr);
            if (category == CAT_READ) {
                if (pageCross) {
                    addr = addrCorrect;
                } else {
                    applyReadOp(currentOp, value);
                }
            } else {
                addr = addrCorrect;
            }
            break;
        }
        case COP_IDX_FIX: {
            uint8_t value = busRead(addr);
            applyReadOp(currentOp, value);
            break;
        }
        case COP_ZP_PTR_ADDR:
            ptr = busRead(pc);
            pc = (uint16_t)(pc + 1);
            break;
        case COP_IZX_DUMMY:
            busRead(ptr);
            ptr = (uint8_t)(ptr + x);
            break;
        case COP_IZX_LO:
            addr = (uint16_t)busRead(ptr);
            break;
        case COP_IZX_HI: {
            uint8_t hi = busRead((uint8_t)(ptr + 1));
            addr = (uint16_t)(((uint16_t)hi << 8) | (addr & 0x00FF));
            baseHi = hi;
            break;
        }
        case COP_INDY_LO:
            addr = (uint16_t)busRead(ptr);
            break;
        case COP_INDY_HI: {
            uint8_t hi = busRead((uint8_t)(ptr + 1));
            finishIndexedAddress(hi, y);
            break;
        }
        case COP_READ_EXEC:
            tempData = busRead(addr);
            applyReadOp(currentOp, tempData);
            break;
        case COP_WRITE_STORE: {
            uint8_t value = storeValue();
            busWrite(addr, value);
            break;
        }
        case COP_RMW_READ:
            tempData = busRead(addr);
            break;
        case COP_RMW_WRITE_OLD:
            busWrite(addr, tempData);
            rmwNewValue = rmwCompute(tempData);
            break;
        case COP_RMW_WRITE_NEW:
            busWrite(addr, rmwNewValue);
            break;
        case COP_BRANCH_OPERAND: {
            tempLo = busRead(pc);
            pc = (uint16_t)(pc + 1);
            bool taken = false;
            switch (currentOp) {
                case OP_BPL: taken = (p & FLAG_N) == 0; break;
                case OP_BMI: taken = (p & FLAG_N) != 0; break;
                case OP_BVC: taken = (p & FLAG_V) == 0; break;
                case OP_BVS: taken = (p & FLAG_V) != 0; break;
                case OP_BCC: taken = (p & FLAG_C) == 0; break;
                case OP_BCS: taken = (p & FLAG_C) != 0; break;
                case OP_BNE: taken = (p & FLAG_Z) == 0; break;
                case OP_BEQ: taken = (p & FLAG_Z) != 0; break;
                default: break;
            }
            if (taken) {
                branchTaken = true;
                uint16_t target = (uint16_t)((int)pc + (int)static_cast<int8_t>(tempLo));
                addr = target;
                pageCross = ((pc & 0xFF00) != (target & 0xFF00));
                pushOp(COP_BRANCH_TAKEN);
                if (pageCross) {
                    pushOp(COP_BRANCH_FIX);
                }
                suppressPollThisCycle = true;
            }
            break;
        }
        case COP_BRANCH_TAKEN: {
            busRead(pc);
            pc = (uint16_t)((pc & 0xFF00) | (addr & 0x00FF));
            break;
        }
        case COP_BRANCH_FIX:
            busRead(pc);
            pc = addr;
            break;
        case COP_JMP_LO:
            tempLo = busRead(pc);
            pc = (uint16_t)(pc + 1);
            break;
        case COP_JMP_HI:
            tempHi = busRead(pc);
            pc = (uint16_t)(((uint16_t)tempHi << 8) | tempLo);
            break;
        case COP_IND_LO:
            tempLo = busRead(pc);
            pc = (uint16_t)(pc + 1);
            break;
        case COP_IND_HI:
            tempHi = busRead(pc);
            pc = (uint16_t)(pc + 1);
            addr = (uint16_t)(((uint16_t)tempHi << 8) | tempLo);
            break;
        case COP_IND_READ_LO:
            tempLo = busRead(addr);
            break;
        case COP_IND_READ_HI: {
            uint16_t highAddr = (uint16_t)((addr & 0xFF00) | ((addr + 1) & 0x00FF));
            tempHi = busRead(highAddr);
            pc = (uint16_t)(((uint16_t)tempHi << 8) | tempLo);
            break;
        }
        case COP_JSR_LO:
            tempLo = busRead(pc);
            pc = (uint16_t)(pc + 1);
            break;
        case COP_JSR_DUMMY:
            busRead((uint16_t)(0x0100 | s));
            break;
        case COP_JSR_PUSH_HI:
            busWrite((uint16_t)(0x0100 | s), (uint8_t)(pc >> 8));
            s = (uint8_t)(s - 1);
            break;
        case COP_JSR_PUSH_LO:
            busWrite((uint16_t)(0x0100 | s), (uint8_t)(pc & 0xFF));
            s = (uint8_t)(s - 1);
            break;
        case COP_JSR_HI: {
            uint8_t hi = busRead(pc);
            pc = (uint16_t)(((uint16_t)hi << 8) | tempLo);
            break;
        }
        case COP_DUMMY_READ_PC:
            busRead(pc);
            break;
        case COP_PUSH_A:
            busWrite((uint16_t)(0x0100 | s), a);
            s = (uint8_t)(s - 1);
            break;
        case COP_PUSH_PHP:
            busWrite((uint16_t)(0x0100 | s), (uint8_t)(p | FLAG_B | FLAG_U));
            s = (uint8_t)(s - 1);
            break;
        case COP_PULL_DUMMY:
            busRead((uint16_t)(0x0100 | s));
            s = (uint8_t)(s + 1);
            break;
        case COP_PULL_A:
            a = busRead((uint16_t)(0x0100 | s));
            setZN(a);
            break;
        case COP_PULL_P: {
            uint8_t value = busRead((uint16_t)(0x0100 | s));
            p = (uint8_t)((value & (FLAG_N | FLAG_V | FLAG_D | FLAG_I | FLAG_Z | FLAG_C)) | FLAG_U);
            break;
        }
        case COP_RTS_PULL_LO:
            tempLo = busRead((uint16_t)(0x0100 | s));
            s = (uint8_t)(s + 1);
            break;
        case COP_RTS_PULL_HI:
            tempHi = busRead((uint16_t)(0x0100 | s));
            pc = (uint16_t)(((uint16_t)tempHi << 8) | tempLo);
            break;
        case COP_RTS_INC:
            busRead(pc);
            pc = (uint16_t)(pc + 1);
            break;
        case COP_RTI_PULL_P: {
            uint8_t value = busRead((uint16_t)(0x0100 | s));
            p = (uint8_t)((value & (FLAG_N | FLAG_V | FLAG_D | FLAG_I | FLAG_Z | FLAG_C)) | FLAG_U);
            s = (uint8_t)(s + 1);
            break;
        }
        case COP_RTI_PULL_LO:
            tempLo = busRead((uint16_t)(0x0100 | s));
            s = (uint8_t)(s + 1);
            break;
        case COP_RTI_PULL_HI:
            tempHi = busRead((uint16_t)(0x0100 | s));
            pc = (uint16_t)(((uint16_t)tempHi << 8) | tempLo);
            break;
        case COP_BRK_PAD:
            busRead(pc);
            pc = (uint16_t)(pc + 1);
            break;
        case COP_PUSH_PCH:
            busWrite((uint16_t)(0x0100 | s), (uint8_t)(pc >> 8));
            s = (uint8_t)(s - 1);
            break;
        case COP_PUSH_PCL:
            busWrite((uint16_t)(0x0100 | s), (uint8_t)(pc & 0xFF));
            s = (uint8_t)(s - 1);
            break;
        case COP_PUSH_P_BRK:
            busWrite((uint16_t)(0x0100 | s), (uint8_t)(p | FLAG_B | FLAG_U));
            s = (uint8_t)(s - 1);
            break;
        case COP_PUSH_P_HW:
            busWrite((uint16_t)(0x0100 | s), (uint8_t)((p | FLAG_U) & (uint8_t)~FLAG_B));
            s = (uint8_t)(s - 1);
            break;
        case COP_VECTOR_LO:
            if (nmiPending) {
                vectorBase = 0xFFFA;
                nmiPending = false;
            } else {
                vectorBase = 0xFFFE;
            }
            tempLo = busRead(vectorBase);
            p = (uint8_t)(p | FLAG_I);
            break;
        case COP_VECTOR_HI: {
            tempHi = busRead((uint16_t)(vectorBase + 1));
            pc = (uint16_t)(((uint16_t)tempHi << 8) | tempLo);
            break;
        }
        case COP_INT_READ:
            busRead(pc);
            break;
        case COP_RESET_STACK:
            busRead((uint16_t)(0x0100 | s));
            s = (uint8_t)(s - 1);
            break;
        case COP_RESET_VECTOR_LO:
            vectorBase = 0xFFFC;
            tempLo = busRead(0xFFFC);
            p = (uint8_t)(p | FLAG_I);
            break;
        case COP_RESET_VECTOR_HI:
            tempHi = busRead(0xFFFD);
            pc = (uint16_t)(((uint16_t)tempHi << 8) | tempLo);
            break;
        default:
            break;
    }
}
