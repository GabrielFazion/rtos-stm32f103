#include <stdio.h>

// Kernel state: queue indexes and the number of loop iterations
int start, end;
int count = 0;

// Return codes and pool size
#define SUCCESS   0
#define FAIL      1
#define REPEAT    2
#define POOL_SIZE 5

char tst1(void){
   printf("Process 1\n");
   return REPEAT;
}

char tst2(void){
   printf("Process 2\n");
   return REPEAT;
}

char tst3(void){
   printf("Process 3\n");
   return REPEAT;
}

typedef char(*ptrFunc)(void);

typedef struct 
{
	ptrFunc func;
	int rescheduleCount;
	int rescheduleLimit;
	int tempo_restante;
} process;

process * pool[POOL_SIZE];

char kernelInit(int c)
{
	start = 0;
	end = 0;
	count = c;
	return SUCCESS;
}

// Sorts the queue by tempo_restante (remaining time), shortest first
void organizaFila() 
{
	int k, j;
	process* temp;
	for (k = start; k != end; k = (k + 1) % POOL_SIZE) 
	{
		for (j = (k + 1) % POOL_SIZE; j != end; j = (j + 1) % POOL_SIZE) 
		{
			if (pool[k]->tempo_restante > pool[j]->tempo_restante) {
				temp = pool[k];
				pool[k] = pool[j];
				pool[j] = temp;
			}
		}
	}
}

char kernelAddProc(process * newProc)
{
	// Check for free space
	if ( ((end+1)%POOL_SIZE) != start)
	{
		pool[end] = newProc;
		end = (end+1)%POOL_SIZE;
		organizaFila();
		return SUCCESS;
	}
	return FAIL;
}

void kernelLoop()
{
	int i = 1;

	for(;;)
	{
		// Any process to run?
		if (start != end)
		{
			// A process that returns REPEAT is queued again, up to rescheduleLimit runs in total
			if ((pool[start]->func() == REPEAT) && (pool[start]->rescheduleCount < pool[start]->rescheduleLimit - 1))
			{
				pool[start]->rescheduleCount++;
				kernelAddProc(pool[start]);
			}
			// Move on to the next process
			start = (start+1)%POOL_SIZE;
		}

		if(i >= count)
			break;
		else
			i++;
	}
}

void main(void)
{
	// {function, rescheduleCount, rescheduleLimit, tempo_restante}
	process p1 = {tst1, 0, 2, 5};
	process p2 = {tst2, 0, 2, 3};
	process p3 = {tst3, 0, 2, 1};

	int ent;
	printf("Num. loop: ");
	scanf("%d", &ent);
	kernelInit(ent);

	// Check that each process was added

	if (kernelAddProc(&p1) == SUCCESS)
		printf("1st process added\n");
	else if(kernelAddProc(&p1) == FAIL)
		printf("1st process failed to added\n");

	if (kernelAddProc(&p2) == SUCCESS)
		printf("2nd process added\n");
	else if(kernelAddProc(&p2) == FAIL)
		printf("2nd process failed to added\n	");

	if (kernelAddProc(&p3) == SUCCESS)
		printf("3rd process added\n");
	else if(kernelAddProc(&p3) == FAIL)
		printf("3rd process failed to added\n");

	kernelLoop();
}
