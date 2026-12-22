typedef struct 
{
    char* processName;
    int time;
}process;

// Circular buffer; one slot stays empty to tell a full buffer from an empty one
#define BUFFERSIZE  4
process buffer[BUFFERSIZE];

// start: oldest entry; end: next free slot
int start=0, end=0;

// Adds a process; does nothing if the buffer is full
void addProc(char *nname, int ntime){

  if ( ((end+1)%BUFFERSIZE) != start){
    buffer[end].processName = nname;
    buffer[end].time = ntime;
    end = (end+1)%(BUFFERSIZE);
  }
}

// Drops the oldest process; does nothing if the buffer is empty
void removeProc (void){

  if (end != start){
    start = (start +1)%(BUFFERSIZE);
  }

}

int isBufferFull()
{
  if((end+1)%BUFFERSIZE == start)
    return 1;
  
  return 0;
}

int isBufferEmpty()
{
  if(start == end)
    return 1;
  
  return 0;
}

void printBuffer(process buffer[])
{
  int i;
  for(i = start; i < end; i++)
  {
    printf("Nome: %s\n", buffer[i].processName);
    printf("Tempo: %d\n", buffer[i].time);
  }
  printf("Start: %d\n", start);
  printf("End: %d\n\n", end);
}

#include "stdio.h"
int main (void)
{
  printf("%d\n",isBufferFull());

  addProc("proc1", 0);
  addProc("proc2", 1);
  addProc("proc3", 2);
  

  printf("%d\n",isBufferFull());

  printBuffer(buffer);

  removeProc();
  removeProc();
  removeProc();

  printBuffer(buffer);

  return 0;
}


