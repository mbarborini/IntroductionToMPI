#include <stdio.h>
#include <mpi.h>

int main(int argc, char* argv[])
{
  int nranks, myid;
  
  MPI_Init(&argc, &argv);
  MPI_Comm_size(MPI_COMM_WORLD, &nranks);
  MPI_Comm_rank(MPI_COMM_WORLD, &myid);

  if (myid == 3){ 
     fprintf(stderr, "Hello world from rank %d out of %d processors\n", myid, nranks);
  }
  else{
    printf("Hello world from rank %d out of %d processors\n", myid, nranks);
  }

  
  MPI_Finalize();

  return 0;
}
