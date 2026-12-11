/*
 *  process_loop.c - the SAFE way to visit every process and every virtual
 *  memory area (VMA). You may copy this pattern into procReport.c (cite it)
 *  and fill in the TODOs yourself.
 *
 *  Needs:  #include <linux/sched/signal.h>   for_each_process()
 *          #include <linux/sched/mm.h>       get_task_mm(), mmput_async()
 *          #include <linux/mm.h>             struct vm_area_struct
 *          #include <linux/version.h>        LINUX_VERSION_CODE
 *
 *  Why the locks?
 *   - The process list can change while we walk it. rcu_read_lock() keeps
 *     every task_struct we can see valid until rcu_read_unlock().
 *   - get_task_mm() takes a reference so the process's memory map cannot be
 *     freed under us (it returns NULL for kernel threads, which have no user
 *     memory). mmput_async() drops the reference without sleeping.
 *   - The mmap lock keeps the list of VMAs from changing while we walk it.
 *     Code inside rcu_read_lock() must not sleep, so we use the "try" form
 *     and skip a process in the rare case that its lock is busy.
 */
	struct task_struct *task;

	rcu_read_lock();
	for_each_process(task) {
		struct mm_struct *mm;
		struct vm_area_struct *vma;
		unsigned long vpage;

		/* TODO: skip processes with PID <= 650 */

		mm = get_task_mm(task);
		if (mm) {
			if (mmap_read_trylock(mm)) {
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 1, 0)
				VMA_ITERATOR(vmi, mm, 0);        /* VMAs live in a maple tree since 6.1 */
				for_each_vma(vmi, vma) {
#else
				for (vma = mm->mmap; vma; vma = vma->vm_next) {   /* linked list before 6.1 */
#endif
					for (vpage = vma->vm_start; vpage < vma->vm_end; vpage += PAGE_SIZE) {
						unsigned long physical_page_addr = virt2phys(mm, vpage);
						/* TODO: count allocated pages, and contiguous vs. non-contiguous pages */
					}
				}
				mmap_read_unlock(mm);
			}
			mmput_async(mm);
		}
		/* TODO: print one CSV line for this process (kernel threads print 0 pages) */
	}
	rcu_read_unlock();
