#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "../Libraries/arrays.h"
#include "../Libraries/linearalgebra.h"

#define N_ROWSCOLS 1024
#define EPS 1e-10

// Performs in-place LU decomposition with partial pivoting: P*A = L*U
int lu_decompose(double *A, int *piv, int n)
{
    for (int i = 0; i < n; i++)
    {
        piv[i] = i;
    }

    for (int k = 0; k < n; k++)
    {
        int max_row = k;
        double max_val = fabs(A[k * n + k]);
        for (int i = k + 1; i < n; i++)
        {
            double val = fabs(A[i * n + k]);
            if (val > max_val)
            {
                max_val = val;
                max_row = i;
            }
        }

        if (max_val < EPS)
        {
            fprintf(stderr, "Matrix is singular or nearly singular at column %d.\n", k);
            return -1;
        }

        if (max_row != k)
        {
            int tmp_piv = piv[k];
            piv[k] = piv[max_row];
            piv[max_row] = tmp_piv;

            double *row_k = &A[k * n];
            double *row_max = &A[max_row * n];
            for (int j = 0; j < n; j++)
            {
                double tmp = row_k[j];
                row_k[j] = row_max[j];
                row_max[j] = tmp;
            }
        }

        double pivot = A[k * n + k];
        double *row_k = &A[k * n];
        for (int i = k + 1; i < n; i++)
        {
            double *row_i = &A[i * n];
            double factor = row_i[k] / pivot;
            row_i[k] = factor;

            for (int j = k + 1; j < n; j++)
            {
                row_i[j] -= factor * row_k[j];
            }
        }
    }

    return 0;
}

// Solves A*x = b using the precomputed LU factors and pivot array
void lu_solve(const double *LU, const int *piv, const double *b, double *x, int n)
{
    // 1. Forward substitution: solve L * y = P * b
    for (int i = 0; i < n; i++)
    {
        double sum = b[piv[i]];
        const double *row_i = &LU[i * n];
        for (int j = 0; j < i; j++)
        {
            sum -= row_i[j] * x[j];
        }
        x[i] = sum;
    }

    // 2. Backward substitution: solve U * x = y
    for (int i = n - 1; i >= 0; i--)
    {
        double sum = x[i];
        const double *row_i = &LU[i * n];
        for (int j = i + 1; j < n; j++)
        {
            sum -= row_i[j] * x[j];
        }
        x[i] = sum / row_i[i];
    }
}

// Matrix-vector multiplication: y = A * x
void mat_vec_mult(const double *A, const double *x, double *y, int n)
{
    for (int i = 0; i < n; i++)
    {
        double sum = 0.0;
        const double *row = &A[i * n];
        for (int j = 0; j < n; j++)
        {
            sum += row[j] * x[j];
        }
        y[i] = sum;
    }
}

// Helper: Print the solution vector x
void print_vector(const double *x, int n)
{
    // printf("\nSolution vector x (%d elements):\n", n);
    for (int i = 0; i < n; i++)
    {
        printf("%14.10f", x[i]);
    }
    printf("\n");
}

int main(void)
{
    int n = (int)N_ROWSCOLS;
    int n2 = (int)N_ROWSCOLS* N_ROWSCOLS;
    double **A = allocate_2d_double( &n, &n); 
    double *LU = allocate_1d_double(&n2);
    double *b = allocate_1d_double( &n); 
    double *x = allocate_1d_double( &n); 
    double *x_true = allocate_1d_double( &n); 
    int *piv = allocate_1d_int( &n); 

    // Generate Postive symmetric matrix
    generate_spd_matrix(42, &n, A);

    // Fake X vector
    for (int i = 0; i < n; i++)
    {
        x_true[i] = (double)i / n + 1.0;
    }

    // Compute b from fake X vecotr
    dgemv(&n, &n, A, x_true, b);
    int k = 0;
    for (size_t i = 0; i < (size_t)N_ROWSCOLS ; i++)
    {
        for (size_t j = 0; j < (size_t)N_ROWSCOLS ; j++)
        {
            LU[k] = A[i][j];
            k++;
        }
    }

    clock_t start = clock();
    if (lu_decompose(LU, piv, N_ROWSCOLS) != 0)
    {
        return 1;
    }
    lu_solve(LU, piv, b, x, N_ROWSCOLS);
    clock_t end = clock();

    double totaltime = (double)(end - start) / CLOCKS_PER_SEC;

    double max_err = 0.0;
    for (int i = 0; i < N_ROWSCOLS; i++)
    {
        double err = fabs(x[i] - x_true[i]);
        if (err > max_err)
            max_err = err;
    }

    printf("Matrix Size:      %d x %d\n", n, n);
    printf("Solver:           LU Decomposition (Partial Pivoting)\n");
    printf("Elapsed Time:     %.4f seconds\n", totaltime);
    printf("Max Error |x-x*|: %.3e\n", max_err);

    print_vector(x, N_ROWSCOLS);

    free(A);
    free(LU);
    free(b);
    free(x);
    free(x_true);
    free(piv);
    return 0;
}