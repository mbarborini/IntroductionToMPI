#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "../Libraries/arrays.h"
#include "../Libraries/linearalgebra.h"

#define N_ROWSCOLS 1024
#define MAX_ITER 2000
#define EPS 1e-10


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
    double **A = allocate_2d_packed_double(&n, &n);
    double *b = allocate_1d_double(&n);
    double *x = allocate_1d_double(&n);
    double *x_true = allocate_1d_double(&n);

    // Generate Postive symmetric matrix
    generate_spd_matrix(42, &n, A);

    // Fake X vector
    for (int i = 0; i < n; i++)
    {
        x_true[i] = (double)i / n + 1.0;
    }

    // Compute b from fake X vecotr 
    dgemv(&n, &n, A, x_true, b);


    // Conjugate Gradient Solver for (A * x = b)
    double *r = allocate_1d_double(&n);
    double *p = allocate_1d_double(&n);
    double *Ap = allocate_1d_double(&n);

    if (!r || !p || !Ap)
    {
        fprintf(stderr, "Memory allocation failed in CG solver.\n");
        free(r);
        free(p);
        free(Ap);
        return -1;
    }

    clock_t start = clock();
    // Initial guess x = 0, so r = b - A*0 = b, and p = r
    for (int i = 0; i < n; i++)
    {
        x[i] = 0.0;
        r[i] = b[i];
        p[i] = r[i];
    }

    double rs_old = ddot(&n, r, r);
    int iter = 0;

    if (rs_old < EPS)
    {
        free(r);
        free(p);
        free(Ap);
        return 0;
    }

    for (iter = 1; iter <= MAX_ITER; iter++)
    {
        dgemv(&n, &n, A, p, Ap);

        double pAp = ddot(&n, p, Ap);
        if (fabs(pAp) < 1e-30)
        {
            fprintf(stderr, "Breakdown: p^T * A * p is near zero.\n");
            break;
        }

        double alpha = rs_old / pAp;

        for (int i = 0; i < n; i++)
        {
            x[i] += alpha * p[i];
            r[i] -= alpha * Ap[i];
        }

        double rs_new = ddot(&n, r, r);

        if (sqrt(rs_new) < EPS)
        {
            break;
        }

        double beta = rs_new / rs_old;

        for (int i = 0; i < n; i++)
        {
            p[i] = r[i] + beta * p[i];
        }

        rs_old = rs_new;
    }

    free(r);
    free(p);
    free(Ap);

    clock_t end = clock();

    double totaltime = (double)(end - start) / CLOCKS_PER_SEC;

    double max_err = 0.0;
    for (int i = 0; i < N; i++)
    {
        double err = fabs(x[i] - x_true[i]);
        if (err > max_err)
            max_err = err;
    }

    printf("Matrix Size:      %d x %d\n", n, n);
    printf("Solver:           Conjugate Gradient\n");
    printf("Iterations:       %d\n", iter);
    printf("Elapsed Time:     %.4f seconds\n", totaltime);
    printf("Residual Error |x-x*| : %.3e\n", max_err);

    print_vector(x, n);

    free(A);
    free(b);
    free(x);
    free(x_true);
    return 0;
}