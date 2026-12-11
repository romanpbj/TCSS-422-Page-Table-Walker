/*
 *  virt2phys() - you may copy this function into procReport.c (cite it).
 *  Updated for Linux 5.15 - 6.x kernels.
 *
 *  Translates one user virtual address of the process with memory map 'mm'
 *  into a physical address by walking the page tables:
 *      pgd -> p4d -> pud -> pmd -> pte
 *  Returns 0 if the page is not in physical memory (never touched, or
 *  swapped out), so it must not be counted as allocated.
 *
 *  Needs:  #include <linux/mm.h>  and  #include <asm/pgtable.h>
 *  Call it only while holding rcu_read_lock() and the process's mmap lock
 *  (see process_loop.c).
 */
static unsigned long virt2phys(struct mm_struct *mm, unsigned long vpage)
{
	pgd_t *pgd;
	p4d_t *p4d;
	pud_t *pud;
	pmd_t *pmd, pmdval;
	pte_t *pte, pteval;

	pgd = pgd_offset(mm, vpage);
	if (pgd_none(*pgd) || pgd_bad(*pgd))
		return 0;
	p4d = p4d_offset(pgd, vpage);
	if (p4d_none(*p4d) || p4d_bad(*p4d))
		return 0;
	pud = pud_offset(p4d, vpage);
	if (pud_none(*pud) || pud_bad(*pud))
		return 0;
	pmd = pmd_offset(pud, vpage);
	pmdval = *pmd;
	if (pmd_none(pmdval))
		return 0;
	if (pmd_trans_huge(pmdval)) {        /* a 2 MB huge page: there is no pte level */
		if (!pmd_present(pmdval))
			return 0;
		return ((unsigned long)pmd_pfn(pmdval) << PAGE_SHIFT) + (vpage & ~PMD_MASK);
	}
	if (pmd_bad(pmdval))
		return 0;
	/* pte_offset_map() is not available to modules on kernels >= 6.5;
	   on 64-bit systems pte_offset_kernel() gives the same pointer. */
	pte = pte_offset_kernel(pmd, vpage);
	if (!pte)
		return 0;
	pteval = *pte;
	if (!pte_present(pteval))            /* never touched, or swapped out */
		return 0;
	return (unsigned long)pte_pfn(pteval) << PAGE_SHIFT;
}
