/*
 *  procReport.c - the most basic Linux kernel module
 *
 *  proc_init() runs when the module is loaded (sudo insmod helloModule.ko);
 *  proc_cleanup() runs when it is removed (sudo rmmod helloModule).
 *  printk()/pr_info() output goes to the kernel log: sudo dmesg | tail
 *
 *  University of Washington, Tacoma
 *  TCSS 422 - Operating Systems
 */
#include <linux/module.h>
#include <linux/sched/signal.h>
#include <linux/sched/mm.h>
#include <linux/mm.h>
#include <linux/version.h>
#include <asm/pgtable.h>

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

static unsigned long count_pages(struct mm_struct *mm,
                                 unsigned long *contig_pages,
                                 unsigned long *noncontig_pages)
{
    struct vm_area_struct *vma;
    unsigned long vpage;
    unsigned long total_pages = 0;
    unsigned long previous_vpage = 0;
    unsigned long previous_physical_page_addr = 0;

    *contig_pages = 0;

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 1, 0)
    VMA_ITERATOR(vmi, mm, 0);
    for_each_vma(vmi, vma) {
#else
    for (vma = mm->mmap; vma; vma = vma->vm_next) {
#endif
        for (vpage = vma->vm_start; vpage < vma->vm_end; vpage += PAGE_SIZE) {
            unsigned long physical_page_addr = virt2phys(mm, vpage);

            if (physical_page_addr != 0) {
                total_pages++;

                // Check if the previous page is contiguous
                if (previous_physical_page_addr != 0 &&
                    vpage == previous_vpage + PAGE_SIZE &&
                    physical_page_addr == previous_physical_page_addr + PAGE_SIZE) {
                    (*contig_pages)++;
                }
            }

            previous_vpage = vpage;
            previous_physical_page_addr = physical_page_addr;
        }
    }

    *noncontig_pages = total_pages - *contig_pages;

    return total_pages;
}

// Test
static int proc_init(void)
{
    struct mm_struct *mm;
    unsigned long total_pages = 0;
    unsigned long contig_pages = 0;
    unsigned long noncontig_pages = 0;

    rcu_read_lock();

    mm = get_task_mm(current);

    if (mm) {
        if (mmap_read_trylock(mm)) {
            total_pages = count_pages(mm, &contig_pages, &noncontig_pages);
            mmap_read_unlock(mm);
        }
        mmput_async(mm);
    }

    rcu_read_unlock();

    printk(KERN_INFO "total_pages: %lu\n", total_pages);
    printk(KERN_INFO "contig_pages: %lu\n", contig_pages);
    printk(KERN_INFO "noncontig_pages: %lu\n", noncontig_pages);

    return 0;
}

static void proc_cleanup(void)
{
	printk(KERN_INFO "procReport: performing cleanup of module\n");
}

MODULE_LICENSE("GPL");
module_init(proc_init);
module_exit(proc_cleanup);
