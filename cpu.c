#include "cpu_common.h"

/* 每个阶段通过 CPU 结构体中的暂存值传递数据。请补全以下六个阶段。 */
void fetch(CPU *cpu)
{
     /* TODO: 校验指令和寄存器编码，处理 halt，读取寄存器字节和立即数，计算 valP。
       完成实现后删除下面的占位状态。 */
       
    uint64_t byte0 = read_mem(cpu, cpu->pc, 1);  /* check addr+len within mem → stat*/
    if (cpu->stat != AOK) return;
    cpu->icode = (int)(byte0 >> 4);
    cpu->ifun = (int)(byte0 & 15);
   
    int instr_valid = 1;
    switch (cpu->icode) {
    case I_HALT:
    case I_NOP:
    case I_IRMOVQ:
    case I_RMMOVQ: 
    case I_MRMOVQ:
    case I_CALL:
    case I_RET:
    case I_PUSHQ:
    case I_POPQ:
        instr_valid = (cpu->ifun == 0);
        break;
    case I_RRMOVQ: /* rrmovq + cmovXX  */
    case I_JMP: /* jXX */
        instr_valid = (cpu->ifun >= 0 && cpu->ifun <= 6);
        break;
    case I_ALU: /*OPq*/
        instr_valid = (cpu->ifun >= 0 && cpu->ifun <= 3); 
        break; 
    default: 
        instr_valid = 0;
        break;
    }
    if (!instr_valid) { 
        cpu->stat = INS;
        return;
    }

    /* initialization */
    cpu->rA = RNONE;
    cpu->rB = RNONE; 
    cpu->valC = 0;
    uint64_t next_pc = cpu->pc + 1;

    if (cpu->icode == I_HALT) {
        cpu->valP = next_pc; /* enter valP */
        cpu->stat = HLT; 
        return; 
    }

    int need_regids = (cpu->icode == I_RRMOVQ || cpu->icode == I_IRMOVQ ||
                       cpu->icode == I_RMMOVQ || cpu->icode == I_MRMOVQ ||
                       cpu->icode == I_ALU || cpu->icode == I_PUSHQ ||
                       cpu->icode == I_POPQ);
    int need_valC = (cpu->icode == I_IRMOVQ || cpu->icode == I_RMMOVQ ||
                     cpu->icode == I_MRMOVQ || cpu->icode == I_JMP || 
                     cpu->icode == I_CALL); 

    if (need_regids) {
        uint64_t reg_byte = read_mem(cpu, next_pc, 1);
        if (cpu->stat != AOK) return;
        cpu->rA = (int)(reg_byte >> 4);
        cpu->rB = (int)(reg_byte & 15);
        int reg_valid = 1; 
        switch (cpu->icode) { /* check rA rB legality */
        case I_RRMOVQ: 
        case I_RMMOVQ:
        case I_MRMOVQ:
        case I_ALU:
            reg_valid = (cpu->rA != RNONE && cpu->rB != RNONE);
            break;
        case I_IRMOVQ:
            reg_valid = (cpu->rA == RNONE && cpu->rB != RNONE);
            break;
        case I_PUSHQ:  /*source rA*/
        case I_POPQ: /*target rA*/
            reg_valid = (cpu->rA != RNONE && cpu->rB == RNONE);
            break;
        default:
            break;
        }
        if (!reg_valid) {
            cpu->stat = INS; 
            return; 
        }
        next_pc += 1;
    }

    if (need_valC) { /* V or Dest */
        cpu->valC = read_mem(cpu, next_pc, 8); 
        if (cpu->stat != AOK) return; 
        next_pc += 8;
    }

    cpu->valP = next_pc; 
}

void decode(CPU *cpu)
{
    /* TODO: 根据指令选择源寄存器，将读取的值写入 valA 和 valB。
       栈操作隐式使用 RSP，RNONE 对应的值为 0。 */

    int srcA = RNONE; 
    int srcB = RNONE;

    /* rA */
    switch (cpu->icode) {
    case I_RRMOVQ: /* rrmovq + cmovXX */
    case I_RMMOVQ: 
    case I_ALU:
    case I_PUSHQ:
        srcA = cpu->rA;
        break; 
    case I_POPQ: /* rsp to find old top */
    case I_RET:
        srcA = RSP;
        break;
    default: 
        srcA = RNONE;
        break;
    }

    /* rB */
    switch (cpu->icode) {
    case I_ALU:
    case I_RMMOVQ: /* addr from rB */
    case I_MRMOVQ: /* addr from rB */
        srcB = cpu->rB;
        break;
    /* with D(rB)*/
    case I_PUSHQ:
    case I_POPQ:  /* rsp move */
    case I_CALL: 
    case I_RET:
        srcB = RSP; 
        break; 
    default:
        srcB = RNONE; 
        break;
    }

    cpu->valA = (srcA == RNONE) ? 0 : cpu->reg[srcA]; 
    cpu->valB = (srcB == RNONE) ? 0 : cpu->reg[srcB];
}

void execute(CPU *cpu)
{
    /* TODO: 选择 ALU 操作数并计算 valE。OPq 更新 ZF、SF、OF。
       条件传送和跳转使用 check_cond 计算 cnd。使用无符号运算实现 64 位回绕。 */
    cpu->valE = 0;
    cpu->cnd = 0;

    uint64_t aluA = 0;
    uint64_t aluB = 0; 
    int alufun = 0; /* 0+ 1- 2& 3^ */

    switch (cpu->icode) {
    case I_RRMOVQ: /* rrmovq/cmovXX: valA + 0 */
    case I_ALU:
        aluA = cpu->valA;
        break;
    case I_IRMOVQ: /* irmovq 经由 ALU 计算 valC + 0 */
    case I_RMMOVQ: 
    case I_MRMOVQ: 
        aluA = cpu->valC;
        break; 
    case I_CALL:
    case I_PUSHQ:
        aluA = (uint64_t)(-8); /* 端口 A 选择 -8 的 64 位无符号补码表示 */
        break; 
    case I_RET:
    case I_POPQ:
        aluA = 8;
        break; 
    default:
        aluA = 0;
        break;
    }

    switch (cpu->icode) {
    case I_RMMOVQ:
    case I_MRMOVQ:
    case I_ALU:
    case I_CALL:
    case I_PUSHQ:
    case I_RET:
    case I_POPQ:
        aluB = cpu->valB;
        break; 
    case I_RRMOVQ:
    case I_IRMOVQ:
        aluB = 0;
        break; 
    default: 
        aluB = 0;
        break;
    }

    alufun = (cpu->icode == I_ALU) ? cpu->ifun : 0;

    switch (alufun) { /* 执行 ALU 算术或逻辑运算，统一采用 uint64_t 实现 64 位无符号回绕 */
    case 0:
        cpu->valE = aluB + aluA;
        break;
    case 1:
        cpu->valE = aluB - aluA;
        break;
    case 2:
        cpu->valE = aluB & aluA;
        break;
    case 3:
        cpu->valE = aluB ^ aluA;
        break;
    default:
        cpu->valE = 0;
        break;
    }

    int set_cc = (cpu->icode == I_ALU);
    if (set_cc) {
        cpu->zf = (cpu->valE == 0);
        cpu->sf = (int)(cpu->valE >> 63); /* sign bit */
        uint64_t signA = aluA >> 63; 
        uint64_t signB = aluB >> 63;
        uint64_t signE = cpu->valE >> 63; 
        if (alufun == 0) { 
            cpu->of = (signA == signB) && (signE != signB);
        } else if (alufun == 1) {
            cpu->of = (signB != signA) && (signE != signB); 
        } else { 
            cpu->of = 0; 
        }
    }

    if (cpu->icode == I_RRMOVQ || cpu->icode == I_JMP) {
        cpu->cnd = check_cond(cpu, cpu->ifun); /* check CC + ifun */
    }
}

void memory_stage(CPU *cpu)
{
    /* TODO: 根据指令访问内存。pushq 写入 valA，call 写入 valP。
       读取操作将结果写入 valM，使用 read_mem 和 write_mem 检查地址。 */
    cpu->valM = 0;

    int mem_read = (cpu->icode == I_MRMOVQ || cpu->icode == I_POPQ || 
                    cpu->icode == I_RET); 
    int mem_write = (cpu->icode == I_RMMOVQ || cpu->icode == I_PUSHQ ||
                     cpu->icode == I_CALL); 

    uint64_t mem_addr = 0; 
    switch (cpu->icode) { 
    case I_RMMOVQ:
    case I_MRMOVQ:
    case I_PUSHQ:
    case I_CALL:
        mem_addr = cpu->valE;
        break; 
    case I_POPQ:
    case I_RET:
        mem_addr = cpu->valA;
        break; 
    default: 
        mem_addr = 0;
        break;
    }

    uint64_t mem_data = 0; /* write */
    switch (cpu->icode) { 
    case I_RMMOVQ:
    case I_PUSHQ:
        mem_data = cpu->valA;
        break; 
    case I_CALL:
        mem_data = cpu->valP; 
        break; 
    default:
        mem_data = 0;
        break; 
    }

    if (mem_read) {
        cpu->valM = read_mem(cpu, mem_addr, 8);
    }
    if (mem_write) {
        write_mem(cpu, mem_addr, 8, mem_data);
    }
}

void write_back(CPU *cpu)
{
    /* TODO: 选择 dstE、dstM 并写入寄存器。
       若两者均为 RSP，valM 应覆盖 valE。 */
    int dstE = RNONE; 
    int dstM = RNONE; 

    switch (cpu->icode) {
    case I_RRMOVQ: /* rrmovq/cmovXX: cnd==1  */
        dstE = cpu->cnd ? cpu->rB : RNONE; 
        break; 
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
        dstE = RNONE;
        break;
    }

    switch (cpu->icode) {
    case I_MRMOVQ:
    case I_POPQ:
        dstM = cpu->rA;
        break; 
    default:
        dstM = RNONE;
        break;
    }

    if (dstE != RNONE) {
        cpu->reg[dstE] = cpu->valE; 
    }
    if (dstM != RNONE) { /*（后写入端口 M，确保 popq %rsp 时 valM 覆盖 valE） */
        cpu->reg[dstM] = cpu->valM; 
    }
}

void update_pc(CPU *cpu)
{
    /* TODO: 按 call、条件跳转、ret 或顺序执行选择下一条指令的地址。 */
    uint64_t new_pc = cpu->valP;

    switch (cpu->icode) {
    case I_CALL:
        new_pc = cpu->valC;
        break; 
    case I_JMP:
        new_pc = cpu->cnd ? cpu->valC : cpu->valP;
        break; 
    case I_RET:
        new_pc = cpu->valM;
        break; 
    default:
        new_pc = cpu->valP;
        break; 
    }

    cpu->pc = new_pc;
}
