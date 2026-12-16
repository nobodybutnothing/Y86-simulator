#include "cpu_common.h"

/* 每个阶段通过 CPU 结构体中的暂存值传递数据。请补全以下六个阶段。 */
void fetch(CPU *cpu)
{
    uint64_t byte0 = read_mem(cpu, cpu->pc, 1);
    if (cpu->stat != AOK)
        return;
    cpu->icode = (int)(byte0 >> 4);
    cpu->ifun = (int)(byte0 & 15);

    cpu->rA = RNONE;
    cpu->rB = RNONE;
    cpu->valC = 0;
    int offset = 1;

    switch (cpu->icode)
    {
    case I_HALT:
        if (cpu->ifun != 0)
        {
            cpu->stat = INS;
            return;
        }
        cpu->stat = HLT;
        cpu->valP = cpu->pc + 1;
        return;
    case I_NOP:
        if (cpu->ifun != 0)
        {
            cpu->stat = INS;
            return;
        }
        break;
    case I_RRMOVQ:
    case I_IRMOVQ:
    case I_RMMOVQ:
    case I_MRMOVQ:
    case I_ALU:
    case I_PUSHQ:
    case I_POPQ:
    {
        int max_ifun = 0;
        if (cpu->icode == I_ALU)
            max_ifun = 3;
        else if (cpu->icode == I_RRMOVQ)
            max_ifun = 6;
        if (cpu->ifun > max_ifun)
        {
            cpu->stat = INS;
            return;
        }
        uint64_t byte1 = read_mem(cpu, cpu->pc + offset, 1);
        if (cpu->stat != AOK)
            return;
        cpu->rA = (int)(byte1 >> 4);
        cpu->rB = (int)(byte1 & 15);
        offset += 1;
        break;
    }
    case I_JMP:
        if (cpu->ifun > 6)
        {
            cpu->stat = INS;
            return;
        }
        break;
    case I_CALL:
    case I_RET:
        if (cpu->ifun != 0)
        {
            cpu->stat = INS;
            return;
        }
        break;
    default:
        cpu->stat = INS;
        return;
    }

    if (cpu->icode == I_IRMOVQ || cpu->icode == I_RMMOVQ ||
        cpu->icode == I_MRMOVQ || cpu->icode == I_JMP ||
        cpu->icode == I_CALL)
    {
        cpu->valC = read_mem(cpu, cpu->pc + offset, 8);
        if (cpu->stat != AOK)
            return;
        offset += 8;
    }

    cpu->valP = cpu->pc + offset;
}

void decode(CPU *cpu)
{
    int srcA = RNONE, srcB = RNONE;
    switch (cpu->icode)
    {
    case I_RRMOVQ:
    case I_RMMOVQ:
    case I_ALU:
    case I_PUSHQ:
        srcA = cpu->rA;
        break;
    case I_POPQ:
    case I_RET:
        srcA = RSP;
        break;
    default:
        break;
    }
    switch (cpu->icode)
    {
    case I_ALU:
    case I_RMMOVQ:
    case I_MRMOVQ:
        srcB = cpu->rB;
        break;
    case I_PUSHQ:
    case I_POPQ:
    case I_CALL:
    case I_RET:
        srcB = RSP;
        break;
    default:
        break;
    }

    cpu->valA = (srcA == RNONE) ? 0 : cpu->reg[srcA];
    cpu->valB = (srcB == RNONE) ? 0 : cpu->reg[srcB];
}

void execute(CPU *cpu)
{
    uint64_t aluA = 0, aluB = 0;
    int alufun = 0;

    switch (cpu->icode)
    {
    case I_RRMOVQ:
        aluA = cpu->valA;
        aluB = 0;
        alufun = 0;
        break;
    case I_IRMOVQ:
        aluA = cpu->valC;
        aluB = 0;
        alufun = 0;
        break;
    case I_RMMOVQ:
    case I_MRMOVQ:
        aluA = cpu->valC;
        aluB = cpu->valB;
        alufun = 0;
        break;
    case I_ALU:
        aluA = cpu->valA;
        aluB = cpu->valB;
        alufun = cpu->ifun;
        break;
    case I_CALL:
    case I_PUSHQ:
        aluA = (uint64_t)-8;
        aluB = cpu->valB;
        alufun = 0;
        break;
    case I_RET:
    case I_POPQ:
        aluA = 8;
        aluB = cpu->valB;
        alufun = 0;
        break;
    default:
        break;
    }

    uint64_t res = 0, of = 0;
    switch (alufun)
    {
    case 0:
        res = aluB + aluA;
        of = ((~(aluB ^ aluA)) & (aluB ^ res)) >> 63;
        break;
    case 1:
        res = aluB - aluA;
        of = ((aluB ^ aluA) & (aluB ^ res)) >> 63;
        break;
    case 2:
        res = aluB & aluA;
        break;
    case 3:
        res = aluB ^ aluA;
        break;
    default:
        break;
    }
    cpu->valE = res;

    if (cpu->icode == I_ALU)
    {
        cpu->zf = (res == 0);
        cpu->sf = (int)((res >> 63) & 1);
        cpu->of = (int)of;
    }

    if (cpu->icode == I_RRMOVQ || cpu->icode == I_JMP)
        cpu->cnd = check_cond(cpu, cpu->ifun);
    else
        cpu->cnd = 1;
}

void memory_stage(CPU *cpu)
{
    uint64_t addr = cpu->valE;
    if (cpu->icode == I_POPQ || cpu->icode == I_RET)
        addr = cpu->valA;

    uint64_t data = 0;
    if (cpu->icode == I_RMMOVQ || cpu->icode == I_PUSHQ)
        data = cpu->valA;
    else if (cpu->icode == I_CALL)
        data = cpu->valP;

    cpu->valM = 0;
    switch (cpu->icode)
    {
    case I_MRMOVQ:
    case I_POPQ:
    case I_RET:
        cpu->valM = read_mem(cpu, addr, 8);
        break;
    case I_RMMOVQ:
    case I_PUSHQ:
    case I_CALL:
        write_mem(cpu, addr, 8, data);
        break;
    default:
        break;
    }
}

void write_back(CPU *cpu)
{
    int dstE = RNONE, dstM = RNONE;

    switch (cpu->icode)
    {
    case I_RRMOVQ:
    case I_IRMOVQ:
    case I_ALU:
        dstE = cpu->rB;
        break;
    case I_PUSHQ:
    case I_POPQ:
    case I_CALL:
    case I_RET:
        dstE = RSP;
        break;
    default:
        break;
    }

    if (cpu->icode == I_MRMOVQ || cpu->icode == I_POPQ)
        dstM = cpu->rA;

    if (cpu->icode == I_RRMOVQ && !cpu->cnd)
        dstE = RNONE;

    if (dstE != RNONE)
        cpu->reg[dstE] = cpu->valE;
    if (dstM != RNONE)
        cpu->reg[dstM] = cpu->valM;
}

void update_pc(CPU *cpu)
{
    if (cpu->icode == I_CALL)
        cpu->pc = cpu->valC;
    else if (cpu->icode == I_JMP && cpu->cnd)
        cpu->pc = cpu->valC;
    else if (cpu->icode == I_RET)
        cpu->pc = cpu->valM;
    else
        cpu->pc = cpu->valP;
}
