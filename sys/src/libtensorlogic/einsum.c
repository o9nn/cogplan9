/*
 * Copyright (C) 2026 by OpenCog Foundation
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
/*
 * Einstein Summation (einsum) Implementation
 * Core tensor contraction operations
 *
 * Format: "indices_A,indices_B->indices_C"
 * Example: "ij,jk->ik" for matrix multiplication
 */

#include <u.h>
#include <libc.h>
#include <plan9cog/tensorlogic.h>

enum {
	Maxin	= 8,		/* most tensors one equation takes */
	Nletter	= 52,		/* a-z and A-Z */
};

static int
letter(int c)
{
	if(c >= 'a' && c <= 'z')
		return c - 'a';
	if(c >= 'A' && c <= 'Z')
		return 26 + c - 'A';
	return -1;
}

/*
 * The einsum of n dense float tensors, for an equation
 * "in1,in2,...->out" in which each letter names an axis.  The result
 * at each place of out is the sum, over every value of the letters not
 * in out, of the product of the inputs.  A letter repeated within one
 * input takes its diagonal, so "ii->" is the trace and "ii->i" the
 * diagonal; an empty out gives a tensor of rank 0.  Axes that share a
 * letter must be the same size.  Returns nil if the equation does not
 * fit the tensors.
 */
static Tensor*
einsumn(char *eq, Tensor **t, int n)
{
	int spec[Maxin][TENSOR_MAX_RANK];
	int size[Nletter], used[Nletter], val[Nletter];
	int letters[Nletter], nl;
	int ospec[TENSOR_MAX_RANK], oshape[TENSOR_MAX_RANK], orank;
	int i, j, k, c, len;
	char *arrow, *p, *q;
	ulong off;
	float *dr, prod;
	Tensor *r;

	if(eq == nil || t == nil || n < 1 || n > Maxin)
		return nil;
	arrow = strstr(eq, "->");
	if(arrow == nil)
		return nil;
	memset(size, 0, sizeof size);
	memset(used, 0, sizeof used);
	nl = 0;
	p = eq;
	for(k = 0; k < n; k++){
		if(t[k] == nil || t[k]->type != TensorFloat || t[k]->data == nil)
			return nil;
		for(q = p; q < arrow && *q != ','; q++)
			;
		len = 0;
		for(; p < q; p++){
			if(*p == ' ')
				continue;
			c = letter(*p);
			if(c < 0 || len == TENSOR_MAX_RANK)
				return nil;
			spec[k][len++] = c;
		}
		if(len != t[k]->rank)
			return nil;
		for(i = 0; i < len; i++){
			c = spec[k][i];
			if(size[c] == 0)
				size[c] = t[k]->shape[i];
			else if(size[c] != t[k]->shape[i])
				return nil;
			if(!used[c]){
				used[c] = 1;
				letters[nl++] = c;
			}
		}
		if(k < n-1){
			if(q >= arrow)
				return nil;	/* fewer inputs named than given */
			p = q + 1;
		}else if(q != arrow)
			return nil;		/* more inputs named than given */
	}
	orank = 0;
	for(p = arrow + 2; *p != '\0'; p++){
		if(*p == ' ')
			continue;
		c = letter(*p);
		if(c < 0 || !used[c] || orank == TENSOR_MAX_RANK)
			return nil;
		for(i = 0; i < orank; i++)
			if(ospec[i] == c)
				return nil;
		ospec[orank] = c;
		oshape[orank++] = size[c];
	}
	for(i = 0; i < nl; i++)
		if(size[letters[i]] <= 0)
			return nil;

	r = tensorcreate(TensorFloat, orank, oshape);
	if(r == nil)
		return nil;
	dr = (float*)r->data;
	memset(val, 0, sizeof val);
	for(;;){
		prod = 1.0;
		for(k = 0; k < n; k++){
			off = 0;
			for(j = 0; j < t[k]->rank; j++)
				off = off * t[k]->shape[j] + val[spec[k][j]];
			prod *= ((float*)t[k]->data)[off];
		}
		off = 0;
		for(j = 0; j < orank; j++)
			off = off * oshape[j] + val[ospec[j]];
		dr[off] += prod;
		for(i = nl - 1; i >= 0; i--){
			if(++val[letters[i]] < size[letters[i]])
				break;
			val[letters[i]] = 0;
		}
		if(i < 0)
			break;
	}
	return r;
}

/* einsum of one tensor (b nil) or two */
Tensor*
tensoreinsum(char *equation, Tensor *a, Tensor *b)
{
	Tensor *t[2];

	t[0] = a;
	t[1] = b;
	return einsumn(equation, t, b == nil ? 1 : 2);
}

Tensor*
tensoreinsum3(char *equation, Tensor *a, Tensor *b, Tensor *c)
{
	Tensor *t[3];

	t[0] = a;
	t[1] = b;
	t[2] = c;
	return einsumn(equation, t, 3);
}

Tensor*
tensoreinsumv(char *equation, Tensor **tensors, int n)
{
	return einsumn(equation, tensors, n);
}

/* Tensor contraction on specified axes */
Tensor*
tensorcontract(Tensor *a, Tensor *b, int *axes_a, int *axes_b, int naxes)
{
	char equation[128];
	char aidx[32], bidx[32], oidx[32];
	int i, j, pos;
	int contracted[TENSOR_MAX_RANK];
	char c;

	if(a == nil || b == nil)
		return nil;

	memset(contracted, 0, sizeof(contracted));

	/* Build index strings */
	pos = 0;
	for(i = 0; i < a->rank; i++){
		c = 'a' + i;
		aidx[pos++] = c;

		/* Check if this axis is contracted */
		for(j = 0; j < naxes; j++){
			if(axes_a[j] == i){
				contracted[i] = 1;
				break;
			}
		}
	}
	aidx[pos] = '\0';

	pos = 0;
	for(i = 0; i < b->rank; i++){
		c = 'a' + a->rank + i;

		/* If contracted, use same index as corresponding A axis */
		for(j = 0; j < naxes; j++){
			if(axes_b[j] == i){
				c = 'a' + axes_a[j];
				break;
			}
		}

		bidx[pos++] = c;
	}
	bidx[pos] = '\0';

	/* Build output indices (non-contracted) */
	pos = 0;
	for(i = 0; i < a->rank; i++){
		if(!contracted[i])
			oidx[pos++] = 'a' + i;
	}
	for(i = 0; i < b->rank; i++){
		int iscontracted = 0;
		for(j = 0; j < naxes; j++){
			if(axes_b[j] == i){
				iscontracted = 1;
				break;
			}
		}
		if(!iscontracted)
			oidx[pos++] = 'a' + a->rank + i;
	}
	oidx[pos] = '\0';

	snprint(equation, sizeof(equation), "%s,%s->%s", aidx, bidx, oidx);
	return tensoreinsum(equation, a, b);
}

/* Trace (sum of diagonal elements) */
Tensor*
tensortrace(Tensor *t)
{
	Tensor *result;
	float *data;
	float sum = 0.0;
	int i, n;
	int shape[1] = {1};

	if(t == nil || t->rank != 2)
		return nil;

	if(t->shape[0] != t->shape[1])
		return nil;

	n = t->shape[0];
	data = (float*)t->data;

	for(i = 0; i < n; i++)
		sum += data[i * n + i];

	result = tensorcreate(TensorFloat, 1, shape);
	if(result != nil){
		((float*)result->data)[0] = sum;
	}

	return result;
}

/* Extract diagonal */
Tensor*
tensordiag(Tensor *t)
{
	Tensor *result;
	float *src, *dst;
	int i, n;
	int shape[1];

	if(t == nil || t->rank != 2)
		return nil;

	n = (t->shape[0] < t->shape[1]) ? t->shape[0] : t->shape[1];
	shape[0] = n;

	result = tensorcreate(TensorFloat, 1, shape);
	if(result == nil)
		return nil;

	src = (float*)t->data;
	dst = (float*)result->data;

	for(i = 0; i < n; i++)
		dst[i] = src[i * t->shape[1] + i];

	return result;
}
