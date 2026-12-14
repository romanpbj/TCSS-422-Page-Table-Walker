/*
 *  procReport.c - process memory report and page-table walker
 *
 *  proc_init() runs when the module is loaded (sudo insmod procReport.ko);
 *  proc_cleanup() runs when it is removed (sudo rmmod procReport).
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

static int pid = -1;
static unsigned long addr = ULONG_MAX;
module_param(pid, int, 0444);
MODULE_PARM_DESC(pid, "PID for optional address walk");
module_param(addr, ulong, 0444);
MODULE_PARM_DESC(addr, "User virtual address for optional walk");

/* Caller holds RCU and the mmap read lock. A false return means the
 * mapping was not observed as resident. Adapted from snippets/virt2phys.c.
 * The PMD lock stabilizes the leaf-table pointer on x86-64; the PTE
 * itself is read once, without changing any page-table entries.
 */
static bool walk_address(struct mm_struct *mm, unsigned long va,
                      unsigned long *physical, const char **reason)
{
    pgd_t *pgd;
    p4d_t *p4d;
    pud_t *pud, pudval;
    pmd_t *pmd, pmdval;
    pte_t *pte, pteval;
    spinlock_t *ptl;
    bool found = false;

    pgd = pgd_offset(mm, va);
    if (pgd_none(*pgd) || pgd_bad(*pgd)) {
        *reason = "pgd_none or pgd_bad";
        return false;
    }
    p4d = p4d_offset(pgd, va);
    if (p4d_none(*p4d) || p4d_bad(*p4d)) {
        *reason = "p4d_none or p4d_bad";
        return false;
    }
    pud = pud_offset(p4d, va);
    pudval = READ_ONCE(*pud);
    if (pud_none(pudval)) {
        *reason = "pud_none";
        return false;
    }
    /* A 1 GiB leaf has no lower-level page tables. */
    if (pud_leaf(pudval)) {
        if (!pud_present(pudval)) {
            *reason = "pud leaf not present";
            return false;
        }
        *physical = ((unsigned long)pud_pfn(pudval) << PAGE_SHIFT)
                    + (va & ~PUD_MASK);
        *reason = "PUD huge page";
        return true;
    }
    if (pud_bad(pudval)) {
        *reason = "pud_bad";
        return false;
    }
    pmd = pmd_offset(pud, va);
    ptl = pmd_lock(mm, pmd);
    pmdval = READ_ONCE(*pmd);
    if (pmd_none(pmdval)) {
        *reason = "pmd_none";
        goto unlock;
    }
    if (pmd_leaf(pmdval) || pmd_trans_huge(pmdval)) {
        if (!pmd_present(pmdval)) {
            *reason = "pmd huge page not present";
            goto unlock;
        }
        *physical = ((unsigned long)pmd_pfn(pmdval) << PAGE_SHIFT)
                    + (va & ~PMD_MASK);
        *reason = "PMD huge page";
        found = true;
        goto unlock;
    }
    if (pmd_bad(pmdval) || !pmd_present(pmdval)) {
        *reason = "pmd_bad or not present";
        goto unlock;
    }
    /* Course snippet uses pte_offset_kernel because newer kernels do
     * not export pte_offset_map to external modules. x86-64 only. */
    pte = pte_offset_kernel(pmd, va);
    if (!pte) {
        *reason = "no PTE pointer";
        goto unlock;
    }
    pteval = READ_ONCE(*pte);
    if (!pte_present(pteval)) {
        *reason = "pte_present failed";
        goto unlock;
    }
    *physical = ((unsigned long)pte_pfn(pteval) << PAGE_SHIFT)
                + (va & ~PAGE_MASK);
    *reason = "PTE present";
    found = true;
unlock:
    spin_unlock(ptl);
    return found;
}

/* Keep the original virt2phys signature used by Roman's count_pages().
 * The counting function passes page-aligned virtual addresses.
 * Source: course snippets/virt2phys.c, shared with Task 5.
 */
static unsigned long virt2phys(struct mm_struct *mm, unsigned long vpage)
{
    unsigned long physical;
    const char *reason;

    if (walk_address(mm, vpage, &physical, &reason))
        return physical;
    return 0;
}

static unsigned long count_pages(struct mm_struct *mm,
                                 unsigned long *contig_pages, // AI-assisted: ChatGPT, 12/10/26, AI Log #6
                                 unsigned long *noncontig_pages) // AI-assisted: ChatGPT, 12/10/26, AI Log
{
    struct vm_area_struct *vma;
    unsigned long vpage;
    unsigned long total_pages = 0; // AI-assisted: ChatGPT, 12/10/26, AI Log #2
    unsigned long previous_vpage = 0; // AI-assisted: ChatGPT, 12/10/26, AI Log #5
    unsigned long previous_physical_page_addr = 0; // AI-assisted: ChatGPT, 12/10/26, AI Log #5

    *contig_pages = 0; // AI-assisted: ChatGPT, 12/10/26, AI Log #6

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 1, 0)
    VMA_ITERATOR(vmi, mm, 0);
    for_each_vma(vmi, vma) {
#else
    for (vma = mm->mmap; vma; vma = vma->vm_next) {
#endif
       // AI-assisted: ChatGPT, 12/10/26, AI Log #1
        for (vpage = vma->vm_start; vpage < vma->vm_end; vpage += PAGE_SIZE) {
            unsigned long physical_page_addr = virt2phys(mm, vpage);

            if (physical_page_addr != 0) { // AI-assisted: ChatGPT, 12/10/26, AI Log #2
                total_pages++; // AI-assisted: ChatGPT, 12/10/26, AI Log #2

                // Check if the previous page is contiguous
                if (previous_physical_page_addr != 0 && // AI-assisted: ChatGPT, 12/10/26, AI Log #3
                    vpage == previous_vpage + PAGE_SIZE && // AI-assisted: ChatGPT, 12/10/26, AI Log #4
                    physical_page_addr == previous_physical_page_addr + PAGE_SIZE) {
                    (*contig_pages)++; // AI-assisted: ChatGPT, 12/10/26, AI Log #3
                }
            }

            previous_vpage = vpage; // AI-assisted: ChatGPT, 12/10/26, AI Log #5
            previous_physical_page_addr = physical_page_addr; // AI-assisted: ChatGPT, 12/10/26, AI Log #5
        }
    }

    *noncontig_pages = total_pages - *contig_pages; // AI-assisted: ChatGPT, 12/10/26, AI Log #6

    return total_pages;
}

/* Quote commas and quotes so unusual comm values still fit one CSV row.
 * A newline is replaced by a space to keep the required one-line format. */
static void csv_name(char *out, const char *name)
{
    bool quote = strchr(name, ',') || strchr(name, '"');
    if (quote)
        *out++ = '"';
    while (*name) {
        if (*name == '"')
            *out++ = '"';
        *out++ = (*name == '\n' || *name == '\r') ? ' ' : *name;
        ++name;
    }
    if (quote)
        *out++ = '"';
    *out = '\0';
}

/* Task 2 and report: adapted from course snippets/process_loop.c.
 * No sleeping while the process list is under RCU.
 */
static void process_report(void)
{
    struct task_struct *task;
    unsigned long sum_total = 0, sum_contig = 0, sum_noncontig = 0;
    unsigned int busy = 0;

    pr_info("PROCESS REPORT:\n");
    pr_info("proc_id,proc_name,contig_pages,noncontig_pages,total_pages\n");
    rcu_read_lock();
    for_each_process(task) {
        struct mm_struct *mm;
        unsigned long total = 0, contig = 0, noncontig = 0;
        char name[TASK_COMM_LEN], csv[2 * TASK_COMM_LEN + 2];

        if (task->pid <= 650)
            continue;
        get_task_comm(name, task);
        csv_name(csv, name);
        mm = get_task_mm(task);
        if (mm) {
            if (mmap_read_trylock(mm)) {
                total = count_pages(mm, &contig, &noncontig);
                mmap_read_unlock(mm);
            } else {
                ++busy;
            }
            mmput_async(mm);
        }
        pr_info("%d,%s,%lu,%lu,%lu\n", task->pid, csv,
                contig, noncontig, total);
        sum_total += total;
        sum_contig += contig;
        sum_noncontig += noncontig;
    }
    rcu_read_unlock();
    pr_info("TOTALS,,%lu,%lu,%lu\n", sum_contig, sum_noncontig, sum_total);
    if (busy)
        pr_info("procReport: %u busy memory maps were reported as zero; rerun for complete counts\n", busy);
}

/* Task 5: separate from the CSV so the report stays uninterrupted. */
static void report_walk(void)
{
    struct task_struct *task;
    bool matched = false;

    rcu_read_lock();
    for_each_process(task) {
        struct mm_struct *mm;
        struct vm_area_struct *vma;
        unsigned long physical;
        const char *reason;
        char name[TASK_COMM_LEN];

        if (task->pid != pid)
            continue;
        matched = true;
        get_task_comm(name, task);
        pr_info("procReport: WALK pid=%d (%s) vaddr=0x%lx\n", pid, name, addr);
        pr_info("procReport:   pgd index=%lu p4d index=%lu pud index=%lu pmd index=%lu pte index=%lu offset=%lu\n",
                (unsigned long)pgd_index(addr), (unsigned long)p4d_index(addr),
                (unsigned long)pud_index(addr), (unsigned long)pmd_index(addr),
                (unsigned long)pte_index(addr), addr & ~PAGE_MASK);
        mm = get_task_mm(task);
        if (!mm) {
            pr_info("procReport:   not in physical memory (no user memory map)\n");
            break;
        }
        if (mmap_read_trylock(mm)) {
            vma = find_vma(mm, addr);
            if (!vma || addr < vma->vm_start) {
                pr_info("procReport:   not in physical memory (outside a VMA)\n");
            } else if (walk_address(mm, addr, &physical, &reason)) {
                pr_info("procReport:   physical address=0x%lx (frame %lu)\n",
                        physical, physical >> PAGE_SHIFT);
                pr_info("procReport:   resolved at %s\n", reason);
            } else {
                pr_info("procReport:   not in physical memory (%s)\n", reason);
            }
            mmap_read_unlock(mm);
        } else {
            pr_info("procReport:   memory map busy; retry walk\n");
        }
        mmput_async(mm);
        break;
    }
    rcu_read_unlock();
    if (!matched)
        pr_info("procReport: WALK pid=%d not found\n", pid);
}

static int proc_init(void)
{
    pr_info("procReport: kernel module initialized\n");
    process_report();
    if (pid > 0 && addr != ULONG_MAX)
        report_walk();
    else if (pid != -1 || addr != ULONG_MAX)
        pr_info("procReport: supply both a positive pid and a user addr to walk\n");
    return 0;
}

static void proc_cleanup(void)
{
	printk(KERN_INFO "procReport: performing cleanup of module\n");
}

MODULE_LICENSE("GPL");
module_init(proc_init);
module_exit(proc_cleanup);
