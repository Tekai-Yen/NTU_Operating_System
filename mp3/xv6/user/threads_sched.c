#include "kernel/types.h"
#include "user/user.h"
#include "user/list.h"
#include "user/threads.h"
#include "user/threads_sched.h"
#include <limits.h>
#define NULL 0

/* default scheduling algorithm */
#ifdef THREAD_SCHEDULER_DEFAULT
struct threads_sched_result schedule_default(struct threads_sched_args args)
{
    struct thread *thread_with_smallest_id = NULL;
    struct thread *th = NULL;
    list_for_each_entry(th, args.run_queue, thread_list) {
        if (thread_with_smallest_id == NULL || th->ID < thread_with_smallest_id->ID)
            thread_with_smallest_id = th;
    }

    struct threads_sched_result r;
    if (thread_with_smallest_id != NULL) {
        r.scheduled_thread_list_member = &thread_with_smallest_id->thread_list;
        r.allocated_time = thread_with_smallest_id->remaining_time;
    } else {
        r.scheduled_thread_list_member = args.run_queue;
        r.allocated_time = 1;
    }

    return r;
}
#endif

/* MP3 Part 1 - Non-Real-Time Scheduling */

// HRRN
#ifdef THREAD_SCHEDULER_HRRN
struct threads_sched_result schedule_hrrn(struct threads_sched_args args)
{
    struct threads_sched_result r;
    struct thread *th = NULL;
    struct thread *best_thread = NULL;
    int best_response_ratio_numerator = 0;
    int best_response_ratio_denominator = 1;
    int current_time = args.current_time;
    
    // Check if run queue is empty
    if (list_empty(args.run_queue)) {
        r.scheduled_thread_list_member = args.run_queue;
        r.allocated_time = 1;
        return r;
    }

    // Find thread with highest response ratio
    list_for_each_entry(th, args.run_queue, thread_list) {
        // Calculate response ratio = (Waiting Time + Burst Time) / Burst Time
        int waiting_time = current_time - th->arrival_time;
        int burst_time = th->processing_time;
        
        // To avoid floating point, use cross-multiplication to compare ratios
        int response_ratio_numerator = waiting_time + burst_time;
        int response_ratio_denominator = burst_time;
        
        // Select thread with highest response ratio, or smallest ID if tie
        if (best_thread == NULL ||
            response_ratio_numerator * best_response_ratio_denominator > 
            best_response_ratio_numerator * response_ratio_denominator ||
            (response_ratio_numerator * best_response_ratio_denominator == 
             best_response_ratio_numerator * response_ratio_denominator && 
             th->ID < best_thread->ID)) {
            best_thread = th;
            best_response_ratio_numerator = response_ratio_numerator;
            best_response_ratio_denominator = response_ratio_denominator;
        }
    }

    r.scheduled_thread_list_member = &best_thread->thread_list;
    r.allocated_time = best_thread->remaining_time; // Non-preemptive, allocate full remaining time
    
    return r;
}
#endif

#ifdef THREAD_SCHEDULER_PRIORITY_RR
// Priority Round-Robin(RR)
struct threads_sched_result schedule_priority_rr(struct threads_sched_args args) 
{
    struct threads_sched_result r;
    struct thread *th = NULL;
    
    // Check if run queue is empty
    if (list_empty(args.run_queue)) {
        r.scheduled_thread_list_member = args.run_queue;
        r.allocated_time = args.time_quantum;
        return r;
    }

    // Find the highest priority (lowest value)
    int highest_priority = INT_MAX;
    list_for_each_entry(th, args.run_queue, thread_list) {
        if (th->priority < highest_priority) {
            highest_priority = th->priority;
        }
    }
    
    // Find the first thread with highest priority - round robin behavior
    // relies on the threads.c moving executed threads to the end of the queue
    int count = 0;
    struct thread *selected_thread = NULL;
    list_for_each_entry(th, args.run_queue, thread_list) {
        if (th->priority == highest_priority) {
            if(selected_thread == NULL)
                selected_thread = th;
            count++;
        }
    }
    
    // Set the allocated time based on time quantum and remaining time
    int allocated_time = args.time_quantum;
    if (selected_thread->remaining_time < allocated_time || count == 1) {
        allocated_time = selected_thread->remaining_time;
    }
    
    r.scheduled_thread_list_member = &selected_thread->thread_list;
    r.allocated_time = allocated_time;
    
    return r;
}
#endif

/* MP3 Part 2 - Real-Time Scheduling*/

#if defined(THREAD_SCHEDULER_EDF_CBS) || defined(THREAD_SCHEDULER_DM)
static struct thread *__check_deadline_miss(struct list_head *run_queue, int current_time)
{
    struct thread *th = NULL;
    struct thread *thread_missing_deadline = NULL;
    list_for_each_entry(th, run_queue, thread_list) {
        if (th->current_deadline <= current_time && th->remaining_time > 0) {
            if (thread_missing_deadline == NULL || th->ID < thread_missing_deadline->ID) {
                thread_missing_deadline = th;
            }
        }
    }
    return thread_missing_deadline;
}
#endif

#ifdef THREAD_SCHEDULER_DM
/* Deadline-Monotonic Scheduling */
static int __dm_thread_cmp(struct thread *a, struct thread *b)
{
    // Compare deadlines for DM (smaller deadline = higher priority)
    if (a->deadline < b->deadline) {
        return 1;  // a has higher priority
    } else if (a->deadline > b->deadline) {
        return -1; // b has higher priority
    } else if (a->ID < b->ID) {
        return 1;  // tie breaker: smaller ID has higher priority
    } else {
        return -1;
    }
}

struct threads_sched_result schedule_dm(struct threads_sched_args args)
{
    struct threads_sched_result r;

    // First check if there is any thread that has already missed its current deadline
    struct thread *thread_missing_deadline = __check_deadline_miss(args.run_queue, args.current_time);
    if (thread_missing_deadline != NULL) {
        r.scheduled_thread_list_member = &thread_missing_deadline->thread_list;
        r.allocated_time = 0;  // Signal deadline miss
        return r;
    }

    // Handle the case where run queue is empty
    if (list_empty(args.run_queue)) {
        r.scheduled_thread_list_member = args.run_queue;
        r.allocated_time = args.time_quantum;
        return r;
    }

    // Find the thread with the shortest deadline (DM policy)
    struct thread *best_thread = NULL;
    struct thread *th = NULL;
    
    list_for_each_entry(th, args.run_queue, thread_list) {
        if (best_thread == NULL || __dm_thread_cmp(th, best_thread) > 0) {
            best_thread = th;
        }
    }
    
    
    int allocated_time = best_thread->remaining_time;
    int time_until_deadline = best_thread->current_deadline - args.current_time;
    if (time_until_deadline <= 0) {
        r.scheduled_thread_list_member = &best_thread->thread_list;
        r.allocated_time = 0;  // Signal deadline miss
        return r;
    }
    if (time_until_deadline < allocated_time) {
        allocated_time = time_until_deadline;
    }

    struct release_queue_entry *next_release = NULL;
    //int next_release_time = INT_MAX;
    
    // Find the next thread to be released
    list_for_each_entry(next_release, args.release_queue, thread_list) {
        if (next_release->release_time > args.current_time && 
            next_release->release_time < args.current_time + allocated_time) {
            // Check if the releasing thread has higher priority (shorter deadline)
            if (next_release->thrd->deadline < best_thread->deadline ||
                (next_release->thrd->deadline == best_thread->deadline && 
                 next_release->thrd->ID < best_thread->ID)) {
                // Limit execution until this higher priority thread arrives
                if (next_release->release_time - args.current_time < allocated_time) {
                    allocated_time = next_release->release_time - args.current_time;
                }
            }
        }
    }
    
    r.scheduled_thread_list_member = &best_thread->thread_list;
    r.allocated_time = allocated_time;
    
    return r;
}
#endif

#ifdef THREAD_SCHEDULER_EDF_CBS
// EDF with CBS comparison
/*
static int __edf_thread_cmp(struct thread *a, struct thread *b)
{
    // Compare current deadlines for EDF
    if (a->current_deadline < b->current_deadline) {
        return 1;  // a has higher priority
    } else if (a->current_deadline > b->current_deadline) {
        return -1; // b has higher priority
    } else if (a->ID < b->ID) {
        return 1;  // tie breaker: smaller ID has higher priority 
    } else {
        return -1;
    }
}
*/
// EDF_CBS scheduler
struct threads_sched_result schedule_edf_cbs(struct threads_sched_args args)
{
    struct threads_sched_result r;
    struct thread *th = NULL;
    
    struct thread *thread_missing_deadline = __check_deadline_miss(args.run_queue, args.current_time);
    if (thread_missing_deadline != NULL && thread_missing_deadline->is_real_time && 
        thread_missing_deadline->cbs.is_hard_rt) {
        r.scheduled_thread_list_member = &thread_missing_deadline->thread_list;
        r.allocated_time = 0;  
        return r;
    }

    if (list_empty(args.run_queue)) {
        r.scheduled_thread_list_member = args.run_queue;
        
        int next_release_time = INT_MAX;
        struct release_queue_entry *next_release = NULL;
        list_for_each_entry(next_release, args.release_queue, thread_list) {
            if (next_release->release_time > args.current_time && 
                next_release->release_time < next_release_time) {
                next_release_time = next_release->release_time;
            }
        }
        
        if (next_release_time != INT_MAX) {
            r.allocated_time = next_release_time - args.current_time;
        } else {
            r.allocated_time = args.time_quantum;
        }
        
        return r;
    }

    list_for_each_entry(th, args.run_queue, thread_list) {
        if (th->is_real_time && !th->cbs.is_hard_rt) {
            if (th->current_deadline <= args.current_time) {
                th->current_deadline = args.current_time + th->period;
                th->cbs.remaining_budget = th->cbs.budget;
                th->cbs.is_throttled = 0;
            }
            
            if (th->cbs.remaining_budget <= 0 && th->remaining_time > 0) {
                th->cbs.is_throttled = 1;
            }
        }
    }

    struct thread *best_thread = NULL;
    list_for_each_entry(th, args.run_queue, thread_list) {
        if (th->is_real_time && !th->cbs.is_hard_rt && th->cbs.is_throttled) {
            continue;
        }
        
        if (best_thread == NULL || 
            th->current_deadline < best_thread->current_deadline || 
            (th->current_deadline == best_thread->current_deadline && th->ID < best_thread->ID)) {
            best_thread = th;
        }
    }
    
    if (best_thread == NULL) {
        r.scheduled_thread_list_member = args.run_queue;
        r.allocated_time = args.time_quantum;
        return r;
    }

    if (best_thread->is_real_time && !best_thread->cbs.is_hard_rt) {
        int time_until_deadline = best_thread->current_deadline - args.current_time;
        if (time_until_deadline > 0) {
            if (best_thread->cbs.remaining_budget * best_thread->period > 
                best_thread->cbs.budget * time_until_deadline) {
                best_thread->current_deadline = args.current_time + best_thread->period;
                best_thread->cbs.remaining_budget = best_thread->cbs.budget;
                
                best_thread = NULL;
                list_for_each_entry(th, args.run_queue, thread_list) {
                    if (th->is_real_time && !th->cbs.is_hard_rt && th->cbs.is_throttled) {
                        continue;
                    }
                    
                    if (best_thread == NULL || 
                        th->current_deadline < best_thread->current_deadline || 
                        (th->current_deadline == best_thread->current_deadline && th->ID < best_thread->ID)) {
                        best_thread = th;
                    }
                }
                
                if (best_thread == NULL) {
                    r.scheduled_thread_list_member = args.run_queue;
                    r.allocated_time = args.time_quantum;
                    return r;
                }
            }
        }
    }
    
    int allocated_time = best_thread->remaining_time;

    if (best_thread->is_real_time && !best_thread->cbs.is_hard_rt && 
        best_thread->cbs.remaining_budget < allocated_time) {
        allocated_time = best_thread->cbs.remaining_budget;
    }

    int time_until_deadline = best_thread->current_deadline - args.current_time;
    if (time_until_deadline < allocated_time) {
        allocated_time = time_until_deadline;
    }
    
    struct release_queue_entry *next_release = NULL;
    list_for_each_entry(next_release, args.release_queue, thread_list) {
        if (next_release->release_time > args.current_time && 
            next_release->release_time < args.current_time + allocated_time) {
            int future_deadline = next_release->release_time + next_release->thrd->period;
            
            if (future_deadline < best_thread->current_deadline ||
                (future_deadline == best_thread->current_deadline && 
                 next_release->thrd->ID < best_thread->ID)) {
                
                if (next_release->release_time - args.current_time < allocated_time) {
                    allocated_time = next_release->release_time - args.current_time;
                }
            }
        }
    }
    
    list_for_each_entry(th, args.run_queue, thread_list) {
        if (th != best_thread) {
            if (th->current_deadline > args.current_time && 
                th->current_deadline < args.current_time + allocated_time) {
                if (th->current_deadline < best_thread->current_deadline ||
                    (th->current_deadline == best_thread->current_deadline && 
                     th->ID < best_thread->ID)) {
                    
                    if (th->current_deadline - args.current_time < allocated_time) {
                        allocated_time = th->current_deadline - args.current_time;
                    }
                }
            }
        }
    }
    
    if (allocated_time <= 0) {
        allocated_time = 1;
    }
    
    r.scheduled_thread_list_member = &best_thread->thread_list;
    r.allocated_time = allocated_time;
    
    return r;
}
#endif