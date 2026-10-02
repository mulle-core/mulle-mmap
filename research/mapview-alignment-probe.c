/*
 * Which of the numbers in SYSTEM_INFO each rule of MapViewOfFile answers to,
 * and what VirtualFree does with an interior address.
 *
 * This is a measurement, not a deliverable: it exists so the next person who
 * has to decide whether a size request must be escalated to 64 KiB can read
 * the answer instead of re-deriving it. See README.md next to this file.
 *
 *   cc=/opt/mulle-clang-project-windows/latest/bin/x86_64-w64-mingw32-clang
 *   $cc -std=gnu11 -o mapview-alignment-probe.exe mapview-alignment-probe.c
 *   wine mapview-alignment-probe.exe
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>


static void   report_region( const char *what, void *p)
{
   MEMORY_BASIC_INFORMATION   mbi;

   if( ! p)
   {
      printf( "  %-46s NULL\n", what);
      return;
   }

   memset( &mbi, 0, sizeof( mbi));
   if( VirtualQuery( p, &mbi, sizeof( mbi)))
      printf( "  %-46s ok   region=%lu  base%%65536=%lu\n",
              what,
              (unsigned long) mbi.RegionSize,
              (unsigned long) ((uintptr_t) p % 65536));
   else
      printf( "  %-46s ok   (VirtualQuery failed %lu)\n",
              what, (unsigned long) GetLastError());
}


static void   report_failure( const char *what)
{
   printf( "  %-46s NULL  err %lu\n", what, (unsigned long) GetLastError());
}


/*
 * The three arguments of MapViewOfFileEx, one at a time: a size, an offset and
 * a desired base address. Only the last two are offset-like.
 */
static void   probe_alignment( void)
{
   SYSTEM_INFO   si;
   HANDLE        file;
   HANDLE        section;
   void         *view;
   void         *second;
   void         *want;

   GetSystemInfo( &si);
   printf( "dwPageSize=%lu  dwAllocationGranularity=%lu\n\n",
           (unsigned long) si.dwPageSize,
           (unsigned long) si.dwAllocationGranularity);

   file = CreateFileA( "probe.dat", GENERIC_READ | GENERIC_WRITE,
                       FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                       CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
   if( file == INVALID_HANDLE_VALUE)
   {
      printf( "CreateFile failed (%lu)\n", (unsigned long) GetLastError());
      return;
   }

   SetFilePointer( file, 200000, NULL, FILE_BEGIN);
   SetEndOfFile( file);

   /* a size: is 4 KiB legal, or is 64 KiB a floor? */
   SetLastError( 0);
   section = CreateFileMappingA( file, NULL, PAGE_READWRITE, 0, 4096, NULL);
   printf( "CreateFileMapping( size=4096)                 %s\n",
           section ? "ok" : "NULL");

   /* the second view needs its own section, so remap per attempt below */
   if( section)
      CloseHandle( section);

   section = CreateFileMappingA( file, NULL, PAGE_READWRITE, 0, 200000, NULL);
   if( ! section)
   {
      printf( "CreateFileMapping failed (%lu)\n", (unsigned long) GetLastError());
      CloseHandle( file);
      return;
   }

   view = MapViewOfFile( section, FILE_MAP_READ, 0, 0, 4096);
   report_region( "MapViewOfFile( size=4096, offset=0)", view);

   SetLastError( 0);
   second = MapViewOfFile( section, FILE_MAP_READ, 0, 4096, 4096);
   if( second)
      report_region( "MapViewOfFile( size=4096, offset=4096)", second);
   else
      report_failure( "MapViewOfFile( size=4096, offset=4096)");

   if( second)
      UnmapViewOfFile( second);

   /* a desired base address: is a page-aligned one enough? */
   if( view)
   {
      want = (char *) view + 4096;
      SetLastError( 0);
      second = MapViewOfFileEx( section, FILE_MAP_READ, 0, 0, 4096, want);
      if( second)
         report_region( "MapViewOfFileEx( base = first view + 4096)", second);
      else
         report_failure( "MapViewOfFileEx( base = first view + 4096)");

      if( second)
         UnmapViewOfFile( second);

      want = (char *) view + 65536;
      SetLastError( 0);
      second = MapViewOfFileEx( section, FILE_MAP_READ, 0, 0, 4096, want);
      if( second)
         report_region( "MapViewOfFileEx( base = first view + 65536)", second);
      else
         report_failure( "MapViewOfFileEx( base = first view + 65536)");

      if( second)
         UnmapViewOfFile( second);

      want = (char *) view + 4096 + 3;
      SetLastError( 0);
      second = MapViewOfFileEx( section, FILE_MAP_READ, 0, 0, 4096, want);
      if( second)
         report_region( "MapViewOfFileEx( base = first view + 4096 + 3)", second);
      else
         report_failure( "MapViewOfFileEx( base = first view + 4096 + 3)");

      if( second)
         UnmapViewOfFile( second);

      UnmapViewOfFile( view);
   }

   CloseHandle( section);
   CloseHandle( file);
}


/*
 * mulle_mmap_free_pages() is UnmapViewOfFile() plus VirtualFree( p, 0,
 * MEM_RELEASE) on Windows, and neither takes a size -- so what freeing an
 * *interior* address does is the platform's business.
 */
static void   probe_interior_free( size_t unit)
{
   MEMORY_BASIC_INFORMATION   mbi;
   char                      *p;
   char                      *q;

   printf( "=== VirtualAlloc( 3 x %lu), then free the middle of unit 1\n",
           (unsigned long) unit);

   p = VirtualAlloc( NULL, unit * 3, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
   if( ! p)
   {
      printf( "  VirtualAlloc failed (%lu)\n", (unsigned long) GetLastError());
      return;
   }

   q = p + unit / 2;
   printf( "  region %p, interior address %p\n", (void *) p, (void *) q);

   SetLastError( 0);
   printf( "  UnmapViewOfFile( interior)         = %d  err %lu\n",
           UnmapViewOfFile( q), (unsigned long) GetLastError());

   SetLastError( 0);
   printf( "  VirtualFree( interior, 0, RELEASE) = %d  err %lu\n",
           VirtualFree( q, 0, MEM_RELEASE), (unsigned long) GetLastError());

   memset( &mbi, 0, sizeof( mbi));
   if( VirtualQuery( p, &mbi, sizeof( mbi)))
      printf( "  the region now: state=%lx size=%lu -> %s\n",
              (unsigned long) mbi.State, (unsigned long) mbi.RegionSize,
              mbi.State == MEM_FREE ? "RELEASED (the whole reservation went)"
                                    : "still ours");
   else
      printf( "  VirtualQuery failed (%lu)\n", (unsigned long) GetLastError());

   if( mbi.State != MEM_FREE)
      VirtualFree( p, 0, MEM_RELEASE);
}


int   main( void)
{
   probe_alignment();
   printf( "\n");
   probe_interior_free( 4096);
   printf( "\n");
   probe_interior_free( 65536);
   return( 0);
}
