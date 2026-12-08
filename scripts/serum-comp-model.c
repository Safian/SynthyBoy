// SynthyBoy - inner loop of scripts/serum-comp-model.py (compiled on first use).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <math.h>

/* model 0 db, 1 lin, 2 pow: per sample gain in dB of a peak / power detector with a static curve and attack / release smoothing */
void comp_model (const double* inst, const double* pw2, int n, int model, double thr, double slope, double pkd, double cp, double ca, double cr, double* out)
{
    double gr = 0.0, pk = 0.0, pw = 0.0, lin = 1.0;
    for (int i = 0; i < n; ++i)
    {
        if (model == 2)
        {
            pw += (pw2[i] - pw) * cp;
            pk = sqrt (pw);
        }
        else
        {
            const double v = inst[i], d = pk * pkd;
            pk = v > d ? v : d;
        }
        const double lev = 20.0 * log10 (pk + 1e-9);
        const double target = lev > thr ? slope * (lev - thr) : 0.0;
        if (model == 1)
        {
            const double tg = pow (10.0, -target / 20.0);
            lin += (tg - lin) * (tg < lin ? ca : cr);
            out[i] = 20.0 * log10 (lin);
        }
        else
        {
            gr += (target - gr) * (target > gr ? ca : cr);
            out[i] = -gr;
        }
    }
}
