#include <stdio.h>
#include <unistd.h>
#include <stdbool.h>
#include <mpi.h>

int main(int argc, char* argv[])
{
  int nranks, myid;
  volatile bool debug = true;
  
  MPI_Init(&argc, &argv);
  MPI_Comm_size(MPI_COMM_WORLD, &nranks);
  MPI_Comm_rank(MPI_COMM_WORLD, &myid);

  printf("PID: %d\n", getpid());

  while (debug){sleep(1);}
  
  printf("Hello world from rank %d out of %d processors PID: %d\n", myid, nranks, getpid());
  
  if (myid == 20){
    printf("That's not my original id!");
  }

  MPI_Finalize();

  return 0;
}
