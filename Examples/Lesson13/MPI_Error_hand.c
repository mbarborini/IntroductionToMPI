#include <mpi.h>
#include <stdio.h>
#include <string.h>



int main(int argc, char *argv[])
{
  int myid, npes,  errcode, errclass, dest;
  int size, tag = 666, i, j;
  float array44[16][4];
  float vect_recv[4];
		
  MPI_Status status;

  MPI_Init(&argc, &argv);
  MPI_Comm_size(MPI_COMM_WORLD, &npes);	
  MPI_Comm_rank(MPI_COMM_WORLD, &myid);

  /* Create 4x4 array on rank 0 */
  if(myid==0) {
    for (i = 0; i < 16; i++)
      for (j=0; j<4; j++)
	array44[i][j] = (float)10*(i+j*0.1);
  }

  /* Install error handler */
  MPI_Comm_set_errhandler(MPI_COMM_WORLD, MPI_ERRORS_RETURN);
  
  MPI_Datatype vect_send;
  MPI_Type_contiguous(4, MPI_FLOAT, &vect_send);
  MPI_Type_commit(&vect_send);

  /* Send rows from process 0 to the other processes */
  if(myid == 0){
    for (i=1;i<npes;i++){
      dest = i;
      if (i==4){dest=-1;}

      errcode = MPI_Send(&array44[i][0], 1, vect_send, dest, tag, MPI_COMM_WORLD);
      
      if (errcode != MPI_SUCCESS){
	MPI_Error_class(errcode, &errclass);
	  if (errclass == MPI_ERR_RANK){
	    fprintf(stderr, "Invalid rank (%d) in call to MPI_Send\n", dest);
	  }
      }
    }
  }
  else if(myid != 4){
    MPI_Recv(vect_recv, 1, vect_send, 0, tag, MPI_COMM_WORLD, &status);
  }
  /* Free vector data */
  MPI_Type_free(&vect_send);

  if (myid != 0){
    for (i = 0; i < 4; i++)
      printf("I am the node %d. I have received element %d, which is %f \n", myid, i,vect_recv[i]);
  }
	

  MPI_Finalize();
}
