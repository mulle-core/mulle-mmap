#include <stdio.h>
#include <stdint.h>
#include <sys/mman.h>
#include <unistd.h>
#include <errno.h>


/*  Does an mmap() address without MAP_FIXED behave like a preference?
 *
 *  mulle_mmap_map_shared_memory() passes the caller's address to mmap() as a
 *  hint, and the whole feature depends on the answer being yes: a second
 *  process must land on the address the first one used, or dlmalloc's pointers
 *  in that region mean nothing. MAP_FIXED would guarantee it by discarding
 *  whatever occupies the range, which is worse than not having it.
 *
 *  Build and run on each platform, in /tmp or anywhere:
 *
 *      cc -O1 -o mmap-hint-probe mmap-hint-probe.c && ./mmap-hint-probe
 */


static void   *hint_map( size_t size, void *at)
{
   return( mmap( at, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0));
}


int   main( void)
{
   size_t   pagesize;
   char     *first;
   char     *occupied;
   char     *got;

   pagesize = (size_t) sysconf( _SC_PAGESIZE);

   //  an address the platform chose, and then gave back, is what a second
   //  process is asked to re-use
   first = hint_map( pagesize, NULL);
   if( first == MAP_FAILED)
   {
      perror( "mmap");
      return( 1);
   }
   fprintf( stderr, "page size %zu, first mapping aligned: %s\n",
                    pagesize, ((uintptr_t) first % pagesize) ? "no" : "yes");
   munmap( first, pagesize);

   got = hint_map( pagesize, first);
   printf( "hint at a free address:      %s\n",
           got == MAP_FAILED ? "failed" : (got == first ? "honoured" : "IGNORED"));
   if( got != MAP_FAILED)
      munmap( got, pagesize);

   occupied = hint_map( pagesize, NULL);
   occupied[0] = 0x3C;
   got         = hint_map( pagesize, occupied);
   printf( "hint at an occupied address: %s\n",
           got == MAP_FAILED ? "failed" : (got == occupied ? "GRANTED" : "elsewhere"));
   printf( "  what was there:            %s\n",
           occupied[0] == 0x3C ? "intact" : "DISCARDED");
   return( 0);
}
