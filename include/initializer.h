//
// Created by diego.villegas on 7/9/2025.
//

#ifndef INITIALIZER_H
#define INITIALIZER_H
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include "pte.h"
#include "pfn.h"

#define PAGE_SIZE                   4096
#define MB(x)                       ((x) * 1024 * 1024)

//
// Deliberately use a physical page pool that is approximately 1% of the
// virtual address space
//
#define NUMBER_OF_PHYSICAL_PAGES   64
// This number includes the disk slot 0, which is ALWAYS full and cannot be used.
// So, technically, we only have 63 available slots
#define NUMBER_OF_DISK_PAGES       64
#define DISK_SIZE_IN_BYTES         (NUMBER_OF_DISK_PAGES * PAGE_SIZE)

// (((VIRTUAL_ADDRESS_SIZE) - ((NUMBER_OF_PHYSICAL_PAGES) * PAGE_SIZE)) + (PAGE_SIZE * 2))

// This is intentionally a power of two so we can use masking to stay
// within bounds.
//  We subtract two here because (1) we know that disk slot 0 is ALWAYS ignored, and (2) we need
//  to ensure that we don't run out of space, meaning we guarantee a free disk slot
// whenever standby list is empty
#define VIRTUAL_ADDRESS_SIZE_IN_PAGES                  (NUMBER_OF_PHYSICAL_PAGES + NUMBER_OF_DISK_PAGES - 2)
#define VIRTUAL_ADDRESS_SIZE_IN_BYTES                  (VIRTUAL_ADDRESS_SIZE_IN_PAGES * PAGE_SIZE)
#define VIRTUAL_ADDRESS_SIZE_IN_UNSIGNED_CHUNKS        (VIRTUAL_ADDRESS_SIZE_IN_BYTES / sizeof (ULONG_PTR))

// Event information
#define START_EVENT_INDEX       0
#define EXIT_EVENT_INDEX        1

#define SUPPORT_MULTIPLE_VA_TO_SAME_PAGE 1

#define NUM_OF_PTES_PER_REGION                          64
#define NUM_OF_PTE_REGIONS                              (VIRTUAL_ADDRESS_SIZE_IN_PAGES / NUM_OF_PTES_PER_REGION)

#define ASSERT(x)   if(!(x)) DebugBreak();


typedef struct _THREAD_INFO {
    // Helps index into its own transfer va
    ULONG ThreadNumber;
    ULONG ThreadId;
    HANDLE ThreadHandle;
    PVOID transferVA;
} THREAD_INFO, *PTHREAD_INFO;

// Variables
typedef struct VMState {
    ULONG NumberOfFaults;
    ULONG64 numPTEsPerRegion;
    ULONG64 numDiskSlotsGlobal;
    MEM_EXTENDED_PARAMETER parameter;
    // Largest Frame Number
    ULONG64 largestFN;
    // Virtual address array/base
    PULONG_PTR vaBase;
    // PTE array called pageTable
    PPTE pageTable;
    // Index that has access to a disk page that is available
    ULONG64 disk_page_index;
    // Array of booleans to show us which disk pages are available
    boolean* disk_pages;
    // Disk
    PVOID disk;
    // Space for disk
    ULONG_PTR disk_size;
    // PFN array
    PPFN pfnarray;
    // Array which holds all the frame numbers
    PULONG_PTR physical_page_numbers;
    ULONG_PTR virtual_address_size_in_unsigned_chunks;
    // Array of transfer vas for each thread so we don't need to waste time with locks (speed up the program)
    PVOID* userTransferVAs;
    PVOID* trimmerTransferVAs;
    PVOID* writerTransferVAs;

    // Events
    HANDLE startEvent;
    HANDLE startTrimmer;
    HANDLE finishTrimmer;
    HANDLE exitEvent;
    HANDLE startWriter;
    HANDLE finishWriter;
    // Locks
    CRITICAL_SECTION bigLock;
    CRITICAL_SECTION freeListLock;
    CRITICAL_SECTION activeListLock;
    CRITICAL_SECTION readingLock;
    CRITICAL_SECTION zeroingPageLock;
    CRITICAL_SECTION modifiedListLock;
    CRITICAL_SECTION standbyListLock;
    CRITICAL_SECTION pageTableLock;
    CRITICAL_SECTION regionsPageTableLock[NUM_OF_PTE_REGIONS];
    CRITICAL_SECTION individualPageTableLock[VIRTUAL_ADDRESS_SIZE_IN_PAGES];
    CRITICAL_SECTION pageLocks[NUMBER_OF_PHYSICAL_PAGES];

    //DEBUG
    boolean pageLocksStatus[NUMBER_OF_PHYSICAL_PAGES];
    boolean pageLocksStatusThreads[3];


    // thread arrays
    PTHREAD_INFO userThreads;
    PTHREAD_INFO trimmerThreads;
    PTHREAD_INFO writerThreads;

    // Lists variables
    // Our doubly linked list containing all of our free pages
    LIST_ENTRY freeList;
    // Our doubly linked list containing all of our active pages
    LIST_ENTRY activeList;
    // Doubly linked list containing pages that have been trimmers and going to be written into disk
    LIST_ENTRY modifiedList;
    // Doubly linked list containing pages that have been written into disk
    LIST_ENTRY standbyList;

    // Sparse array indexed by frame number. See initializeVirtualMemory for design rational
    PPFN PFN_base;

}VMState;

extern VMState vmState;

// Initialize Functions
HANDLE CreateSharedMemorySection (
    VOID
    );
void initialize_lists(PULONG_PTR physical_page_numbers, PPFN pfnArray, ULONG_PTR physical_page_count);
void initialize_disk_space();
void initializeVirtualMemory();
void initializeEvents();
void initializeThreads();
void initializeVirtualMemory();
void initializeLocks();


#endif //INITIALIZER_H
