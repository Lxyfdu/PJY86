#include "cpu_common.h"

/* 每个阶段通过 CPU 结构体中的暂存值传递数据。请补全以下六个阶段。 */
void fetch(CPU *cpu)
{
    uint64_t byte0 = read_mem(cpu, cpu->pc, 1);
    if (cpu->stat != AOK) return;
    cpu->icode = (int)(byte0 >> 4);
    cpu->ifun = (int)(byte0 & 15);
    /* TODO: 校验指令和寄存器编码，处理 halt，读取寄存器字节和立即数，计算 valP。
    完成实现后删除下面的占位状态。 */
    
    //校验指令编码
    if (cpu->icode > I_POPQ) //检查icode上限，POPQ是最大的指令编码
    {
        cpu->stat = INS;  // 记录为非法指令，并结束取指
        return ;          
    }

    int max_ifun = 0;
    if (cpu->icode == I_RRMOVQ || cpu->icode == I_JMP) 
        max_ifun = 6;
    else if (cpu->icode == I_ALU)
        max_ifun = 3;
    if (cpu->ifun > max_ifun) //检查ifun上限
    {
        cpu->stat = INS;  
        return ;
    }

    //特判halt指令
    if (cpu->icode == I_HALT) 
    {
        cpu->valP = cpu->pc + 1;
        cpu->stat = HLT; //标记为正常停机
    return ;
    }

    //计算valP，提取rA,rB,valC
    uint64_t cursor = cpu->pc + 1;//cursor指向正在处理的地址
    cpu->rA = RNONE;    //初始化默认值
    cpu->rB = RNONE;
    cpu->valC = 0;
    int has_reg = 0;
    int has_valC = 0;

    switch (cpu->icode) //根据指令编码判断是否有寄存器字节，立即数
    {
        //有寄存器字节和8字节数值
        case I_IRMOVQ:
        case I_RMMOVQ:
        case I_MRMOVQ:
            has_reg = 1;
            has_valC = 1;
            break ;
        //只有寄存器字节
        case I_RRMOVQ:
        case I_ALU:
        case I_PUSHQ:
        case I_POPQ:
            has_reg = 1;
            break ;
        //只有数值
        case I_JMP:
        case I_CALL:
            has_valC = 1;
            break ;
        default:
            break ;
    }

    if (has_reg)//处理寄存器字节
    {
        uint64_t reg_byte = read_mem(cpu, cursor, 1);
        if (cpu->stat != AOK)
            return ;
        //左四位和右四位分别是两个寄存器编号
        cpu->rA = (int)(reg_byte >> 4);
        cpu->rB = (int)(reg_byte & 0xF);

        // irmovq 的 rA 必须是 F，pushq 和 popq 的 rB 必须是 F，其他需要寄存器编号的位置不能填 F
        // 实际读到的编号是否为 RNONE，必须与指令格式的要求一致
        if ((cpu->rA == RNONE) != (cpu->icode == I_IRMOVQ) ||
            (cpu->rB == RNONE) != (cpu->icode == I_PUSHQ || cpu->icode == I_POPQ))
        {
            cpu->stat = INS;
            return ;
        }
        cursor ++; 
    }

    if (has_valC)
    {
        cpu->valC = read_mem(cpu, cursor, 8);
        if (cpu->stat != AOK)
            return ;
        cursor += 8;
    }
    // 当前指令已经读完，cursor就是下一条顺序指令的地址
    cpu->valP = cursor;
}

void decode(CPU *cpu)
{
    /* TODO: 根据指令选择源寄存器，将读取的值写入 valA 和 valB。
       栈操作隐式使用 RSP，RNONE 对应的值为 0。 */
    int srcA = RNONE;
    int srcB = RNONE;//目标寄存器初始化

    switch (cpu->icode)
    {
        case I_RRMOVQ:
            //r到r指令，只读来源rA
            srcA = cpu->rA;
            break ;

        case I_RMMOVQ:
        case I_ALU:
            //r到m/ALU指令，需要来源和目标寄存器
            srcA = cpu->rA;
            srcB = cpu->rB;
            break;

        case I_MRMOVQ:
            //m到r指令，只读基址rB
            srcB = cpu->rB;
            break;

        case I_PUSHQ:
            //rA提供要压入的值，RSP是固定的栈寄存器
            srcA = cpu->rA;
            srcB = RSP;
            break;

        case I_CALL:
            //访存时压栈，RSP是固定的栈寄存器
            srcB = RSP;
            break;

        case I_POPQ:
        case I_RET:
            //旧栈指针既用于定位栈顶，也用于计算更新后的栈指针
            srcA = RSP;
            srcB = RSP;
            break;

        default:
            break;
    }

    // RNONE 置零，其他的读取寄存器值
    cpu->valA = (srcA == RNONE) ? 0 : cpu->reg[srcA];
    cpu->valB = (srcB == RNONE) ? 0 : cpu->reg[srcB];
}

void execute(CPU *cpu)
{
    /* TODO: 选择 ALU 操作数并计算 valE。OPq 更新 ZF、SF、OF。
       条件传送和跳转使用 check_cond 计算 cnd。使用无符号运算实现 64 位回绕。 */
    cpu->valE = 0;
    cpu->cnd = 0;

    switch (cpu->icode)
    {
        case I_RRMOVQ:
            //传送的结果值就是原始值，同时进行条件判断
            cpu->valE = cpu->valA;
            cpu->cnd = check_cond(cpu, cpu->ifun);
            break ;

        case I_IRMOVQ:
            //结果就是立即数valC
            cpu->valE = cpu->valC;
            break ;

        case I_RMMOVQ:
        case I_MRMOVQ:
            //计算内存地址，结果就是基址加位移valC
            cpu->valE = cpu->valB + cpu->valC;
            break ;

        case I_PUSHQ:
        case I_CALL:
            //压栈，结果就是栈顶减8
            cpu->valE = cpu->valB - 8;
            break ;

        case I_POPQ:
        case I_RET:
            //弹栈，结果就是栈顶加8
            cpu->valE = cpu->valB + 8;
            break ;

        case I_JMP:
            //判断跳不跳
            cpu->cnd = check_cond(cpu, cpu->ifun);
            break ;

        case I_ALU:
        {
            uint64_t a = cpu->valA;
            uint64_t b = cpu->valB;//按要求，用64位无符号数计算

            switch (cpu->ifun)
            {
                case 0: cpu->valE = b + a; break ;
                case 1: cpu->valE = b - a; break ;
                case 2: cpu->valE = b & a; break ;
                case 3: cpu->valE = b ^ a; break ;
                default: return ; 
            }

            //取操作数和结果的最高位，用来判断有符号溢出
            int sa = (int)(a >> 63);
            int sb = (int)(b >> 63);
            int se = (int)(cpu->valE >> 63);

            cpu->zf = (cpu->valE == 0);//0标准位，结果是否为0
            cpu->sf = se;//符号位，结果的最高位
            cpu->of = 0;
            if (cpu->ifun == 0)//加法：两个操作数同号、结果与它们异号时发生溢出
                cpu->of = (sa == sb && se != sb);
            else if (cpu->ifun == 1)//减法：两个操作数异号、结果与被减数b异号时发生溢出
                cpu->of = (sa != sb && se != sb);
            break ;
        }

        default:
            break ;
    }
}

void memory_stage(CPU *cpu)
{
    /* TODO: 根据指令访问内存。pushq 写入 valA，call 写入 valP。
       读取操作将结果写入 valM，使用 read_mem 和 write_mem 检查地址。 */
    cpu->valM = 0;
    
    switch (cpu->icode)
    {
        case I_RMMOVQ:
        case I_PUSHQ:
            //写入的都是 valA：前者写到有效地址，后者写到新栈顶
            write_mem(cpu, cpu->valE, 8, cpu->valA);
            break ;

        case I_CALL:
            //把返回地址 valP 写到新栈顶
            write_mem(cpu, cpu->valE, 8, cpu->valP);
            break ;

        case I_MRMOVQ:
            //从 Execute 算出的有效地址读取 8 字节
            cpu->valM = read_mem(cpu, cpu->valE, 8);
            break ;

        case I_POPQ:
        case I_RET:
            //从旧栈顶读取 8 字节
            cpu->valM = read_mem(cpu, cpu->valA, 8);
            break ;

        default:
            break ;
    }
}

void write_back(CPU *cpu)
{
    /* TODO: 选择 dstE、dstM 并写入寄存器。
       若两者均为 RSP，valM 应覆盖 valE。 */
    int dstE = RNONE;//初始化目标寄存器为 RNONE
    int dstM = RNONE;

    switch (cpu->icode)//根据指令类型选择目标寄存器
    {
        case I_RRMOVQ:
            //条件成立时才写入目标寄存器
            if (cpu->cnd)
                dstE = cpu->rB;
            break ;
        case I_IRMOVQ:
        case I_ALU:
            dstE = cpu->rB;
            break ;
        case I_MRMOVQ:
            dstM = cpu->rA;
            break ;
        case I_PUSHQ:
        case I_CALL:
        case I_RET:
            dstE = RSP;
            break ;
        case I_POPQ:
            dstE = RSP;
            dstM = cpu->rA;
            break ;
        default:
            break ;
    }

    //先写 valE，再写 valM，满足要求的valM 覆盖 valE
    if (dstE != RNONE)
        cpu->reg[dstE] = cpu->valE;
    if (dstM != RNONE)
        cpu->reg[dstM] = cpu->valM;
}

void update_pc(CPU *cpu)
{
    /* TODO: 按 call、条件跳转、ret 或顺序执行选择下一条指令的地址。 */
    switch (cpu->icode)
    {
        case I_CALL:
            //跳到被调用函数的入口
            cpu->pc = cpu->valC;
            break ;
        case I_JMP:
            //条件成立就跳到目标地址，否则执行紧跟在后面的指令
            cpu->pc = cpu->cnd ? cpu->valC : cpu->valP;
            break ;
        case I_RET:
            //用访存阶段从旧栈顶读出的返回地址更新 PC
            cpu->pc = cpu->valM;
            break ;
        default:
            //其他不改变执行顺序的指令，直接执行下一条
            cpu->pc = cpu->valP;
            break ;
    }
}
