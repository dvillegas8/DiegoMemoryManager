//
// Created by diego.villegas on 7/9/2025.
#include "../include/lists.h"

#include "util.h"

// Method which adds a new entry into our free list
void add_entry(PLIST_ENTRY head, PFN* newpfn) {
    PLIST_ENTRY previousNewestEntry = head->Blink;
    // Makes new entry/pfn Blink point towards the entry before it
    newpfn->entry.Blink = previousNewestEntry;
    // Make the "entry before" Flink point towards our new entry/pfn
    previousNewestEntry->Flink = &newpfn->entry;
    // Make the new entry/pfn Flink point towards the head
    newpfn->entry.Flink = head;
    // Make the head Blink point towards our new entry/pfn
    head->Blink = &newpfn->entry;
}

// Get a free page from the free list
PPFN pop_page(PLIST_ENTRY head) {
    // Check for empty list
    if (head->Flink == head) {
        return NULL;
    }
    // Get the page/PFN we want to remove
    PPFN freePage = (PPFN)head->Flink;
    // Get the PFN after our freepage
    PPFN nextPage = (PPFN)freePage->entry.Flink;
    // Make head Flink point towards nextpage
    head->Flink = &nextPage->entry;
    // Make nextpage blink point towards head
    nextPage->entry.Blink = head;
    ASSERT(isValidFrame(freePage));
    // Make page we removed point towards itself as it doesn't belong to any list at the moment
    freePage->entry.Flink = &freePage->entry;
    freePage->entry.Blink = &freePage->entry;
    return freePage;
}

// Get a page from the active list
// This is used when we run out of pages from the free list, hence we choose
// a "victim" from the active list that we will repurpose
PPFN find_victim(PLIST_ENTRY head) {
    if (head->Flink == head) {
        printf("find_victim : empty list");
        return NULL;
    }
    // Grab the last page in the list
    PPFN victim = (PPFN)head->Blink;
    // Grab the 2nd to last page
    PPFN pageBefore = (PPFN)victim->entry.Blink;
    // Make 2nd to last page point towards head
    pageBefore->entry.Flink = head;
    // Make head blink point towards 2nd to last page
    head->Blink = &pageBefore->entry;
    return victim;
}
// Returns a physical page for a fault (either first touch or a hard fault), never
// returns NULL
// The pages can come from the following places:
// 1. Free list - nobody owns it
// 2. StandbyList - for REPURPOSE: the page still holds the owner's data, which is
// also on disk, so we take it and change the old owner's PTE to disk format
// 3. Neither - wake up the trimmer and wait for the writer to finish a batch then try again
// Important Note: Caller must zero page since there still may be old owner's data
PPFN getFreePage() {
    PLIST_ENTRY head;
    PPFN freePage;

    freePage = NULL;
    while(freePage == NULL){
        EnterCriticalSection(&vmState.freeListLock);
        head = &vmState.freeList;
        // Try grabbing a page from the free list first. No owner, so no PTE needs updating
        if(!IsListEmpty(head)) {
            freePage = pop_page(head);
        }
        LeaveCriticalSection(&vmState.freeListLock);
        if (freePage == NULL) {
            // Need to repurpose since we didn't grab a page from the free list
            // Repurposing means editing the PTE, so grab the page table lock first
            // Lock Hierarchy: page table -> list -> page
            EnterCriticalSection(&vmState.pageTableLock);
            EnterCriticalSection(&vmState.standbyListLock);
            head = &vmState.standbyList;
            // Check if standby list is empty
            if(!IsListEmpty(head)) {
                // Get a page from the standby list
                freePage = pop_page(head);
                EnterCriticalSection(&vmState.pageLocks[freePage->lockIndex]);
                // For debugging purposes
                vmState.pageLocksStatus[freePage->lockIndex] = 1;
                ASSERT(freePage->diskIndex < NUMBER_OF_DISK_PAGES);
                // Turn old PTE into disk format
                PPTE old_pte = freePage->pte;
                ASSERT(old_pte);
                ASSERT(old_pte->DiskFormat.invalid == 0);
                // old owner's data lives on disk, so update the old pte to
                // include the disk slot the data lives in
                old_pte->DiskFormat.diskIndex = freePage->diskIndex;
                // Clear diskIndex in page since it is being repurposed
                freePage->diskIndex = 0;
                old_pte->DiskFormat.status = PTE_ON_DISK;
                // TODO: Double check that valid bit is set to 0
                vmState.pageLocksStatus[freePage->lockIndex] = 0;
                LeaveCriticalSection(&vmState.pageLocks[freePage->lockIndex]);
            }
            LeaveCriticalSection(&vmState.standbyListLock);
            LeaveCriticalSection(&vmState.pageTableLock);
        }
        // Out of pages: start trimmer and wait for writer to finish since only
        // then pages will be available on standby, All locks are released above,
        // so trimmer and writer can run
        if (freePage == NULL) {
            SetEvent(vmState.startTrimmer);
            WaitForSingleObject(vmState.finishWriter, INFINITE);
        }
    }
    return freePage;
}
// Removes a page (pageRemoved) from anywhere in whatever list it belongs too
// Used mainly for soft faults, to rescue a page from the modified or standby list
// Caller must hold that list's lock (we know what list the page belongs to using pfn->status)
// Afterward, the caller is responsible for updating status
void removePage(PLIST_ENTRY pageRemoved) {
    // Get the page after
    PLIST_ENTRY after = pageRemoved->Flink;
    // Get the page before
    PLIST_ENTRY previous = pageRemoved->Blink;
    // Connect the list together after removal
    after->Blink = previous;
    previous->Flink = after;
    // Page doesn't belong to any list, make it point towards itself
    pageRemoved->Flink = pageRemoved;
    pageRemoved->Blink = pageRemoved;
}
