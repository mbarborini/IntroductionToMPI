#include <math.h>
#include <mpi.h>
#include <omp.h>
#include <stdio.h>
#include <stdlib.h>
#include "../Libraries/arrays.h"

#define N_GRID_POINTSX 512   // Interior grid points along x
#define N_GRID_POINTSY 512   // Interior grid points along y
#define N_TEMP_STEPS 100000    // Number of time steps
#define D 1.0                // Thermal diffusion constant
#define L 1.0                // Length of the side of the plane

int main(int argc, char *argv[])
{
   int provided;
   MPI_Init_thread(NULL, NULL, MPI_THREAD_FUNNELED, &provided);
   //MPI_Init(NULL, NULL);
   int num_of_ranks;
   MPI_Comm_size(MPI_COMM_WORLD, &num_of_ranks);
   int mpi_rank;
   MPI_Comm_rank(MPI_COMM_WORLD, &mpi_rank);

   // Integration variables and stability conditions
   double dx = L / (N_GRID_POINTSX + 1);
   double dy = L / (N_GRID_POINTSY + 1);
   double dt = 0.124 / D * ((dx * dx) + (dy * dy));
   double rx = D * dt / (dx * dx);
   double ry = D * dt / (dy * dy);

   double t0, t1, t2, t3;
   double dt_ini = 0.0;
   double dt_comm = 0.0;
   double dt_calc = 0.0;
   double dt_print = 0.0;
   double dt_collecting_heat_map = 0.0;
   double dt_tot = 0.0;

   // Initial time
   t0 = MPI_Wtime();

   // Check if number of grid points is divisible by the number of ranks.
   if (N_GRID_POINTSY * N_GRID_POINTSX % num_of_ranks != 0)
   {
      if (mpi_rank == 0)
      {
         fprintf(stderr, "ERROR!!! Number of grid points not divisible by the number of MPI tasks.\n");
      }
      MPI_Finalize();
      return 0;
   }

   // Check best partitioning:
   int n_ranksx;
   int n_ranksy;
   long long comm;
   if (argc == 3)
   {
      // Convert string arguments to integers using atoi()
      if (mpi_rank == 0)
      {
         n_ranksx = atoi(argv[1]);
         n_ranksy = atoi(argv[2]);
         comm = 2LL * (n_ranksx - 1) * N_GRID_POINTSY;  // left/right column halos across all ranks
         comm += 2LL * (n_ranksy - 1) * N_GRID_POINTSX; // top/bottom row halos across all ranks
      }
   }
   else if (argc == 1)
   {
      if (mpi_rank == 0)
      {
         int sqrt_num_of_ranks = (int)sqrt((double)num_of_ranks);
         int n_ranksx_tmp;
         int n_ranksy_tmp;
         long long lower_comm;
         for (n_ranksx_tmp = 1; n_ranksx_tmp <= sqrt_num_of_ranks; n_ranksx_tmp++)
         {
            n_ranksy_tmp = (int)num_of_ranks / n_ranksx_tmp;
            if (num_of_ranks % n_ranksx_tmp == 0 && N_GRID_POINTSY % n_ranksy_tmp == 0 && N_GRID_POINTSX % n_ranksx_tmp == 0)
            {
               comm = 2LL * (n_ranksx_tmp - 1) * N_GRID_POINTSY;  // left/right column halos across all ranks
               comm += 2LL * (n_ranksy_tmp - 1) * N_GRID_POINTSX; // top/bottom row halos across all ranks
               if (n_ranksx_tmp == 1 || comm < lower_comm)
               {
                  lower_comm = comm;
                  n_ranksx = n_ranksx_tmp;
                  n_ranksy = n_ranksy_tmp;
               }
            }
         }
         comm = lower_comm;
      }
   }
   else
   {
      if (mpi_rank == 0)
      {
         printf("ERROR!!! Usage: %s <rows> <columns> \n", argv[0]);
      }
      MPI_Finalize();
      return -1;
   }

   MPI_Bcast(&n_ranksx, 1, MPI_INT, 0, MPI_COMM_WORLD);
   MPI_Bcast(&n_ranksy, 1, MPI_INT, 0, MPI_COMM_WORLD);

   if (mpi_rank == 0)
   {
      printf("====================================================================\n");
      printf("Total number of MPI tasks                     : %d\n", num_of_ranks);
      printf("Total number of OMP threads                   : %d\n", omp_get_max_threads());
      printf("Topology of the MPI ranks (x,y)               : %d %d\n", n_ranksx, n_ranksy);
      printf("Number of doubles to be communicated per step : %lld\n", comm);
   }

   int ranks_per_dims[2] = {n_ranksx, n_ranksy}; // X,Y grid
   int periods[2] = {0, 0};                      // Non-periodic boundaries
   int reorder = 1;
   MPI_Comm MPI_COMM_2D;

   // Create 2D Cartesian Communicator
   MPI_Cart_create(MPI_COMM_WORLD, 2, ranks_per_dims, periods, reorder, &MPI_COMM_2D);

   int coords[2], left, right, up, down;
   MPI_Comm_rank(MPI_COMM_2D, &mpi_rank);
   // Find the coordinates of a give rank
   MPI_Cart_coords(MPI_COMM_2D, mpi_rank, 2, coords);

   // Find neighbors along dimension 1 (columns) 0 (rows)
   MPI_Cart_shift(MPI_COMM_2D, 0, 1, &left, &right);
   MPI_Cart_shift(MPI_COMM_2D, 1, 1, &down, &up);

   /* for (int i = 0; i < num_of_ranks; i++)
   {
      if (i == mpi_rank)
      {
         printf("Rank %d at (%d, %d) -> Left: %d, Right: %d, Down: %d, Up: %d\n",
                mpi_rank, coords[0], coords[1], left, right, down, up);
      }
   }*/

   // Number of local grid points
   int n_local_xpoints = N_GRID_POINTSX / n_ranksx;
   int n_local_ypoints = N_GRID_POINTSY / n_ranksy;
   // Number of allocatable elements (they include the boundaries):
   int alloc_columns = n_local_xpoints + 2;
   int alloc_rows = n_local_ypoints + 2;
   double **u = allocate_2d_packed_double(&alloc_rows, &alloc_columns);
   double **u_new = allocate_2d_packed_double(&alloc_rows, &alloc_columns);

   // Zero-initialize both arrays so boundary & ghost cells start at 0.0
   #pragma omp parallel for schedule(static)
   for (int i = 0; i < alloc_columns; i++)
   {
      u[0][i] = 0.0;
      u[alloc_rows - 1][i] = 0.0;
   }
   #pragma omp parallel for schedule(static)
   for (int i = 0; i < alloc_rows; i++)
   {
      u[i][0] = 0.0;
      u[i][alloc_columns - 1] = 0.0;
   }
   #pragma omp parallel for schedule(static)
   for (int i = 1; i <= n_local_ypoints; i++)
   {
      double y = (coords[1] * n_local_ypoints + i) * dy;
      for (int j = 1; j <= n_local_xpoints; j++)
      {
         double x = (coords[0] * n_local_xpoints + j) * dx;
         u[i][j] = exp(-((x - L / 2.0) * (x - L / 2.0) + (y - L / 2) * (y - L / 2)) / 0.01);
      }
   }
   // We define the Column and Row MPI type
   MPI_Datatype MPI_COLUMN, MPI_ROW;
   MPI_Type_vector(n_local_ypoints, 1, n_local_xpoints+2, MPI_DOUBLE, &MPI_COLUMN);
   MPI_Type_commit(&MPI_COLUMN);
   MPI_Type_contiguous(n_local_xpoints, MPI_DOUBLE, &MPI_ROW);
   MPI_Type_commit(&MPI_ROW);

   // Time after initialization
   t1 = MPI_Wtime();
   dt_ini = t1 - t0;

   if (mpi_rank == 0)
   {
      printf("====================================================================\n");
      printf("Starting the calcuation \n");
   }

   for (int step = 1; step <= N_TEMP_STEPS; step++)
   {

      t1 = MPI_Wtime();
      // Send down boundary to DOWN neighbor, receive into up ghost cell from UP neighbor
      MPI_Sendrecv(&u[1][1], 1, MPI_ROW, down, 0,
                   &u[n_local_ypoints + 1][1], 1, MPI_ROW, up, 0,
                   MPI_COMM_2D, MPI_STATUS_IGNORE);

      // Send up boundary to UP neighbor, receive into down ghost cell from DOWN neighbor
      MPI_Sendrecv(&u[n_local_ypoints][1], 1, MPI_ROW, up, 1,
                   &u[0][1], 1, MPI_ROW, down, 1,
                   MPI_COMM_2D, MPI_STATUS_IGNORE); 
         
      // Send left boundary to LEFT neighbor, receive into right ghost cell from RIGHT neighbor
      MPI_Sendrecv(&u[1][1], 1, MPI_COLUMN, left, 3,
                   &u[1][n_local_xpoints + 1], 1, MPI_COLUMN, right, 3,
                   MPI_COMM_2D, MPI_STATUS_IGNORE);

      // Send right boundary to RIGHT neighbor, receive into left ghost cell from LEFT neighbor
      MPI_Sendrecv(&u[1][n_local_xpoints], 1, MPI_COLUMN, right, 4,
                   &u[1][0], 1, MPI_COLUMN, left, 4,
                   MPI_COMM_2D, MPI_STATUS_IGNORE);
      
      t2 = MPI_Wtime();

      // Update interior grid points
      #pragma omp parallel for schedule(static) 
      for (int i = 1; i <= n_local_ypoints; i++)
      {
         for (int j = 1; j <= n_local_xpoints; j++)
         {
            u_new[i][j] = u[i][j] +
                          rx * (u[i + 1][j] - 2.0 * u[i][j] + u[i - 1][j]) +
                          ry * (u[i][j + 1] - 2.0 * u[i][j] + u[i][j - 1]);
         }
      }

      double **temp = u;
      u = u_new;
      u_new = temp;
      t3 = MPI_Wtime();

      dt_comm += t2 - t1;
      dt_calc += t3 - t2;
   }

   MPI_Type_free(&MPI_ROW);
   MPI_Type_free(&MPI_COLUMN);

   t1 = MPI_Wtime();

   // Collect heat map.
   double **u_tot;
   if (mpi_rank == 0)
   {
      alloc_columns = N_GRID_POINTSX;
      alloc_rows = N_GRID_POINTSY;
      u_tot = allocate_2d_packed_double(&alloc_rows, &alloc_columns);
   }

   MPI_Datatype MPI_LOCAL_ROW, MPI_GLOBAL_ROW;
   MPI_Type_vector(n_local_ypoints, n_local_xpoints, n_local_xpoints + 2, MPI_DOUBLE, &MPI_LOCAL_ROW);
   MPI_Type_commit(&MPI_LOCAL_ROW);
   MPI_Type_vector(n_local_ypoints, n_local_xpoints, N_GRID_POINTSX, MPI_DOUBLE, &MPI_GLOBAL_ROW);
   MPI_Type_commit(&MPI_GLOBAL_ROW);

   for (int i = 1; i < num_of_ranks; i++)
   {
      int coords_rank[2];
      if (mpi_rank == 0)
      {
         MPI_Cart_coords(MPI_COMM_2D, i, 2, coords_rank);
         // printf("%d, %d, %d, %d\n", i, mpi_rank, coords_rank[0] * n_local_xpoints, coords_rank[1] * n_local_ypoints);
         MPI_Recv(
             &u_tot[coords_rank[1] * n_local_ypoints][coords_rank[0] * n_local_xpoints],
             1, MPI_GLOBAL_ROW,
             i, i, MPI_COMM_2D, MPI_STATUS_IGNORE);
      }
      else if (mpi_rank == i)
      {
         MPI_Send(&u[1][1], 1, MPI_LOCAL_ROW, 0, mpi_rank, MPI_COMM_2D);
      }
   }
   MPI_Type_free(&MPI_GLOBAL_ROW);
   MPI_Type_free(&MPI_LOCAL_ROW);

   t2 = MPI_Wtime();

   dt_collecting_heat_map = t2 - t1;

   // Print heat map
   if (mpi_rank == 0)
   {
      FILE *heat_map;
      heat_map = fopen("heat_map.dat", "w");
      for (int i = 0; i < n_local_ypoints; i++)
      {
         for (int j = 0; j < n_local_xpoints; j++)
         {
            u_tot[i][j] = u[i+1][j+1];
         }
      }
      for (int i = 0; i < N_GRID_POINTSY; i++)
      {
         for (int j = 0; j < N_GRID_POINTSX; j++)
         {
            fprintf(heat_map, "%10.5f\n", u_tot[i][j]);
         }
         fprintf(heat_map, "\n");
      }
      fclose(heat_map);
   }

   t3 = MPI_Wtime();
   dt_print = t3 - t2;

   dt_tot = t3 - t0;
   // Compute average time differences and print them
   if (mpi_rank == 0)
   {
      MPI_Reduce(MPI_IN_PLACE, &dt_ini, 1, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
      MPI_Reduce(MPI_IN_PLACE, &dt_calc, 1, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
      MPI_Reduce(MPI_IN_PLACE, &dt_comm, 1, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
      MPI_Reduce(MPI_IN_PLACE, &dt_collecting_heat_map, 1, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
      MPI_Reduce(MPI_IN_PLACE, &dt_print, 1, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
      MPI_Reduce(MPI_IN_PLACE, &dt_tot, 1, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
   }
   else
   {
      MPI_Reduce(&dt_ini, NULL, 1, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
      MPI_Reduce(&dt_calc, NULL, 1, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
      MPI_Reduce(&dt_comm, NULL, 1, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
      MPI_Reduce(&dt_collecting_heat_map, NULL, 1, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
      MPI_Reduce(&dt_print, NULL, 1, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
      MPI_Reduce(&dt_tot, NULL, 1, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);
   }
   if (mpi_rank == 0)
   {
      printf("====================================================================\n");
      printf("Average initialization time per rank  : %8.3f seconds\n", dt_ini / ((double)num_of_ranks));
      printf("Average calculation time per rank     : %8.3f seconds\n", dt_calc / ((double)num_of_ranks));
      printf("Average communication time per rank   : %8.3f seconds\n", dt_comm / ((double)num_of_ranks));
      printf("Average time for collecting the H.Map : %8.3f seconds\n", dt_collecting_heat_map / ((double)num_of_ranks));
      printf("Average time for printing             : %8.3f seconds\n", dt_print / ((double)num_of_ranks));
      printf("Average Total time                    : %8.3f seconds\n", dt_tot / ((double)num_of_ranks));
      printf("====================================================================\n");
   }

   MPI_Finalize();
   return 0;
}
