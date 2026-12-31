#include "cpu.h"
#include "mmu.h"

// Eragiketa-kodeak
#define OP_LD    0x0u
#define OP_ST    0x1u
#define OP_ADD   0x2u
#define OP_EXIT  0xFu

int hwharia_agindua_exekutatu(HWThread *hw)
{
    uint32_t paddr;

    // 1. FETCH: PCak adierazten duen agindua IRra ekarri
    if (mmu_helbidea_itzuli(&hw->mmu, hw->ptbr, hw->pc, &paddr) != 0 ||
        mem_read(hw->mmu.mem, paddr, &hw->ir) != 0)
        return -1;

    // 2. DECODE: aginduaren zatiak atera
    uint32_t opcode = hw->ir >> 28;
    uint32_t rd     = (hw->ir >> 24) & 0xFu;   // st-n iturburu-erregistroa da
    uint32_t rf1    = (hw->ir >> 20) & 0xFu;
    uint32_t rf2    = (hw->ir >> 16) & 0xFu;
    uint32_t addr   = hw->ir & 0x00FFFFFFu;

    // 3. EXECUTE
    switch (opcode)
    {
    case OP_LD:
        if (mmu_helbidea_itzuli(&hw->mmu, hw->ptbr, addr, &paddr) != 0 ||
            mem_read(hw->mmu.mem, paddr, &hw->regs[rd]) != 0)
            return -1;
        break;
    case OP_ST:
        if (mmu_helbidea_itzuli(&hw->mmu, hw->ptbr, addr, &paddr) != 0 ||
            mem_write(hw->mmu.mem, paddr, hw->regs[rd]) != 0)
            return -1;
        break;
    case OP_ADD:
        hw->regs[rd] = hw->regs[rf1] + hw->regs[rf2];
        break;
    case OP_EXIT:
        return 1;
    default:
        return -1;
    }

    // 4. Hurrengo agindura
    hw->pc += WORD_BYTES;
    return 0;
}