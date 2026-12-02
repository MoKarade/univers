#!/bin/bash
# Banc d'arbitrage reproductible : GIZMO (MFM + COOLING + GALSF, WSL2 CPU) sur un disque gazeux isolé léger
# partagé octet pour octet avec GazThermique CPU (pipeline/arbitres/comparer_gizmo_gaz.py).
#
# Sorties écrites dans OUT_DIR (défaut /mnt/c/tmp/natif/arbitrage-gaz) :
#   - disque_arbitrage_ics.hdf5 / disque_arbitrage_ics.npz (conditions initiales identiques)
#   - gizmo_resultats.npz (instantanés GIZMO t = 0..50 Ma + SFR)
#   - gizmo_run.log, gizmo_sfr.txt
#
# Usage (depuis WSL2) : bash pipeline/arbitres/wsl/gizmo_vs_gaz_thermique.sh [OUT_DIR]
set -euo pipefail

OUT_DIR="${1:-/mnt/c/tmp/natif/arbitrage-gaz}"
WORK_DIR="$HOME/arbitres/gizmo-gaz-banc"
GIZMO_BIN="$HOME/arbitres/gizmo/GIZMO"
TREECOOL_SRC="$HOME/arbitres/gizmo/cooling/TREECOOL"
NPROC="${NPROC:-4}"

if [ ! -x "$GIZMO_BIN" ]; then
    echo "ERREUR : binaire GIZMO absent ($GIZMO_BIN). Lancer d'abord pipeline/arbitres/wsl/gizmo_isodisk.sh" >&2
    exit 1
fi

mkdir -p "$WORK_DIR/output" "$OUT_DIR"
rm -rf "$WORK_DIR/output"/*
cp "$TREECOOL_SRC" "$WORK_DIR/TREECOOL"

echo "[1/3] Génération des conditions initiales identiques (N_gaz=2048, N_halo=2048)..."
python3 - "$WORK_DIR/disque_arbitrage_ics.hdf5" "$OUT_DIR/disque_arbitrage_ics.npz" << 'PYEOF'
import math, sys
import h5py
import numpy as np

hdf5_path, npz_path = sys.argv[1], sys.argv[2]
rng = np.random.default_rng(20261202)

G = 4.30091e-6          # kpc (km/s)^2 / M_sun
UNIT_MASS = 1.0e10      # M_sun (convention GIZMO standard : 1e10 M_sun)
N_GAS = 2048
N_HALO = 2048

M_GAS = 1.0e10          # M_sun
R_D = 3.0               # kpc (longueur d'échelle exponentielle)
H_Z = 0.25              # kpc (demi-épaisseur sech^2)
R_MAX = 15.0            # kpc

M_HALO = 2.0e11         # M_sun (halo de Hernquist)
A_HALO = 15.0           # kpc
R_HALO_MAX = 80.0       # kpc

# 1) Halo de Hernquist en équilibre approché (vitesse isotrope Eddington / dispersion Jeans analytique)
u_h = rng.uniform(0.0, (R_HALO_MAX / (R_HALO_MAX + A_HALO)) ** 2, N_HALO)
r_h = A_HALO * np.sqrt(u_h) / np.maximum(1.0 - np.sqrt(u_h), 1e-6)
cos_th = rng.uniform(-1.0, 1.0, N_HALO)
sin_th = np.sqrt(np.maximum(1.0 - cos_th ** 2, 0.0))
phi_h = rng.uniform(0.0, 2.0 * math.pi, N_HALO)
pos_h = np.stack([r_h * sin_th * np.cos(phi_h), r_h * sin_th * np.sin(phi_h), r_h * cos_th], axis=1)

# Dispersion 1D de Hernquist (Hernquist 1990, éq. 10)
x_h = r_h / A_HALO
sig2 = (G * M_HALO / (12.0 * A_HALO)) * (
    12.0 * x_h * (1.0 + x_h) ** 3 * np.log((1.0 + x_h) / np.maximum(x_h, 1e-6))
    - (x_h / (1.0 + x_h)) * (25.0 + 52.0 * x_h + 42.0 * x_h ** 2 + 12.0 * x_h ** 3)
)
sig_h = np.sqrt(np.maximum(sig2, 1.0))
vel_h = rng.normal(0.0, 1.0, (N_HALO, 3)) * sig_h[:, None]
vel_h -= vel_h.mean(axis=0, keepdims=True)
pos_h -= pos_h.mean(axis=0, keepdims=True)
m_h = np.full(N_HALO, M_HALO / N_HALO, dtype=np.float64)

# 2) Disque gazeux exponentiel : échantillonnage radial exact p(R) ~ R exp(-R/R_d) tronqué à R_MAX
Rs = []
while len(Rs) < N_GAS:
    cand = rng.gamma(2.0, R_D, N_GAS * 2)
    cand = cand[cand < R_MAX]
    Rs.extend(cand.tolist())
R_g = np.array(Rs[:N_GAS], dtype=np.float64)
phi_g = rng.uniform(0.0, 2.0 * math.pi, N_GAS)
# Profil vertical sech^2(z / (2 H_Z)) -> z = H_Z * arctanh(u)
u_z = rng.uniform(-0.98, 0.98, N_GAS)
z_g = H_Z * np.arctanh(u_z)
pos_g = np.stack([R_g * np.cos(phi_g), R_g * np.sin(phi_g), z_g], axis=1)

# Vitesse circulaire d'équilibre dans halo + disque (approximation sphérique + Freeman)
r_sph = np.sqrt(R_g ** 2 + z_g ** 2)
m_enc_h = M_HALO * (r_sph / (r_sph + A_HALO)) ** 2
m_enc_g = M_GAS * (1.0 - (1.0 + R_g / R_D) * np.exp(-R_g / R_D))
v_circ = np.sqrt(G * (m_enc_h + m_enc_g) / np.maximum(r_sph, 0.1))
vel_g = np.stack([-v_circ * np.sin(phi_g), v_circ * np.cos(phi_g), np.zeros(N_GAS)], axis=1)
# Petite turbulence initiale (5 km/s)
vel_g += rng.normal(0.0, 5.0, (N_GAS, 3))
m_g = np.full(N_GAS, M_GAS / N_GAS, dtype=np.float64)

# Énergie interne initiale : T0 = 2e5 K (proche du pic de refroidissement radiatif CIE -> contraste clair)
# Gaz ionisé solaire : mu = 0,599, gamma = 5/3 -> K_PAR_U = 48,38 K / (km/s)^2
X, Y, Z_SOL = 0.7381, 0.2485, 0.0134
GAMMA = 5.0 / 3.0
MU = 1.0 / (2.0 * X + 0.75 * Y + 0.5 * Z_SOL)
M_P = 1.67262192e-24
K_B = 1.380649e-16
K_PAR_U = (GAMMA - 1.0) * MU * M_P * 1.0e10 / K_B
T0 = 2.0e5
u_g = np.full(N_GAS, T0 / K_PAR_U, dtype=np.float64)      # (km/s)^2, même unité que GIZMO InternalEnergy !

# Sauvegarde HDF5 pour GIZMO en simple précision (GIZMO compilé sans INPUT_IN_DOUBLEPRECISION)
pos_g32, vel_g32, m_g32, u_g32 = (a.astype(np.float32) for a in (pos_g, vel_g, m_g, u_g))
pos_h32, vel_h32, m_h32 = (a.astype(np.float32) for a in (pos_h, vel_h, m_h))
with h5py.File(hdf5_path, 'w') as f:
    h = f.create_group('Header')
    h.attrs['NumPart_ThisFile'] = np.array([N_GAS, N_HALO, 0, 0, 0, 0], dtype=np.int32)
    h.attrs['NumPart_Total'] = np.array([N_GAS, N_HALO, 0, 0, 0, 0], dtype=np.uint32)
    h.attrs['NumPart_Total_HighWord'] = np.zeros(6, dtype=np.uint32)
    h.attrs['MassTable'] = np.zeros(6, dtype=np.float64)
    h.attrs['Time'] = 0.0
    h.attrs['Redshift'] = 0.0
    h.attrs['BoxSize'] = 200.0
    h.attrs['NumFilesPerSnapshot'] = 1
    h.attrs['Omega0'] = 0.315
    h.attrs['OmegaLambda'] = 0.685
    h.attrs['HubbleParam'] = 0.674
    h.attrs['Flag_Sfr'] = 1
    h.attrs['Flag_Cooling'] = 1
    h.attrs['Flag_StellarAge'] = 1
    h.attrs['Flag_Metals'] = 0
    h.attrs['Flag_Feedback'] = 0
    h.attrs['Flag_DoublePrecision'] = 0

    g0 = f.create_group('PartType0')
    g0.create_dataset('Coordinates', data=pos_g32)
    g0.create_dataset('Velocities', data=vel_g32)
    g0.create_dataset('Masses', data=(m_g32 / UNIT_MASS).astype(np.float32))
    g0.create_dataset('ParticleIDs', data=np.arange(1, N_GAS + 1, dtype=np.uint32))
    g0.create_dataset('InternalEnergy', data=u_g32)

    g1 = f.create_group('PartType1')
    g1.create_dataset('Coordinates', data=pos_h32)
    g1.create_dataset('Velocities', data=vel_h32)
    g1.create_dataset('Masses', data=(m_h32 / UNIT_MASS).astype(np.float32))
    g1.create_dataset('ParticleIDs', data=np.arange(N_GAS + 1, N_GAS + N_HALO + 1, dtype=np.uint32))

# Sauvegarde NPZ pour GazThermique CPU (mêmes valeurs exactes que celles lues par GIZMO)
np.savez(npz_path, pos_g=pos_g32.astype(np.float64), vel_g=vel_g32.astype(np.float64),
         m_g=m_g32.astype(np.float64), u_g=u_g32.astype(np.float64),
         pos_h=pos_h32.astype(np.float64), vel_h=vel_h32.astype(np.float64),
         m_h=m_h32.astype(np.float64), T0=T0, K_PAR_U=K_PAR_U)
print(f"IC écrites : {N_GAS} gaz (M={M_GAS:.2e} M_sun, T0={T0:.0e} K) + {N_HALO} halo (M={M_HALO:.2e} M_sun)")
PYEOF

cat > "$WORK_DIR/disque_arbitrage.params" << 'EOF'
InitCondFile                       disque_arbitrage_ics
OutputDir                          output
TimeMax                            0.051135
BoxSize                            200
TimeBetSnapshot                    0.010227
MaxSizeTimestep                    0.00051135
DesNumNgb                          32
MaxNumNgbDeviation                 0.1
UnitLength_in_cm                   3.085678e21
UnitMass_in_g                      1.989e43
UnitVelocity_in_cm_per_s           100000
SofteningGas                       0.05
Softening_Type1                    0.20
Softening_Type2                    0.10
Softening_Type3                    0.10
Softening_Type4                    0.05
Softening_Type5                    0.05
SofteningGasMaxPhys                0.05
Softening_Type1_MaxPhysLimit       0.20
Softening_Type2_MaxPhysLimit       0.10
Softening_Type3_MaxPhysLimit       0.10
Softening_Type4_MaxPhysLimit       0.05
Softening_Type5_MaxPhysLimit       0.05
MinGasTemp                         10000
InitGasTemp                        200000
ErrTolIntAccuracy                  0.01
CourantFac                         0.2
MaxRMSDisplacementFac              0.1
ErrTolForceAcc                     0.001
ErrTolTheta                        0.7
TimeBetStatistics                  0.010227
MaxMemSize                         2000
ResubmitOn                         0
ResubmitCommand                    none
CritPhysDensity                    0.1
SfEffPerFreeFall                   0.01
TimeLimitCPU                       180
EOF

echo "[2/3] Exécution GIZMO (MFM + COOLING + GALSF, $NPROC processus MPI, 0 -> 50 Ma)..."
cd "$WORK_DIR"
T0_SEC=$(date +%s)
timeout 200 mpirun -np "$NPROC" "$GIZMO_BIN" disque_arbitrage.params 0 > "$OUT_DIR/gizmo_run.log" 2>&1
T1_SEC=$(date +%s)
echo "GIZMO terminé en $((T1_SEC - T0_SEC)) s"
grep -E "Sync-Point|bye" "$OUT_DIR/gizmo_run.log" | tail -4 || true
ls -lh "$WORK_DIR/output"/snapshot_*.hdf5
cp "$WORK_DIR/output/sfr.txt" "$OUT_DIR/gizmo_sfr.txt" 2>/dev/null || true
cp "$WORK_DIR/output/energy.txt" "$OUT_DIR/gizmo_energy.txt" 2>/dev/null || true
cp "$WORK_DIR/disque_arbitrage_ics.hdf5" "$OUT_DIR/disque_arbitrage_ics.hdf5"

echo "[3/3] Export des instantanés GIZMO vers $OUT_DIR/gizmo_resultats.npz..."
python3 - "$WORK_DIR/output" "$OUT_DIR/gizmo_resultats.npz" "$((T1_SEC - T0_SEC))" << 'PYEOF'
import glob, os, sys
import h5py
import numpy as np

out_dir, dst_npz, wall_s = sys.argv[1], sys.argv[2], float(sys.argv[3])
snaps = sorted(glob.glob(os.path.join(out_dir, 'snapshot_*.hdf5')))
if not snaps:
    raise SystemExit("Aucun instantané GIZMO trouvé")

UNIT_MASS = 1.0e10
T_UNIT_MA = 977.79222168      # Ma par unité de temps GIZMO (kpc / (km/s))
data = {'n_snaps': len(snaps), 'wall_s': wall_s}

for idx, sp in enumerate(snaps):
    with h5py.File(sp, 'r') as f:
        t_ma = float(f['Header'].attrs['Time']) * T_UNIT_MA
        data[f't_ma_{idx}'] = t_ma
        if 'PartType0' in f:
            g0 = f['PartType0']
            data[f'pos_g_{idx}'] = g0['Coordinates'][:]
            data[f'vel_g_{idx}'] = g0['Velocities'][:]
            data[f'm_g_{idx}'] = g0['Masses'][:] * UNIT_MASS
            data[f'u_g_{idx}'] = g0['InternalEnergy'][:]
            data[f'rho_g_{idx}'] = g0['Density'][:] * UNIT_MASS
            if 'ElectronAbundance' in g0:
                data[f'ne_g_{idx}'] = g0['ElectronAbundance'][:]
        if 'PartType1' in f:
            g1 = f['PartType1']
            data[f'pos_h_{idx}'] = g1['Coordinates'][:]
            data[f'vel_h_{idx}'] = g1['Velocities'][:]
            data[f'm_h_{idx}'] = g1['Masses'][:] * UNIT_MASS
        if 'PartType4' in f:
            g4 = f['PartType4']
            data[f'pos_s_{idx}'] = g4['Coordinates'][:]
            data[f'vel_s_{idx}'] = g4['Velocities'][:]
            data[f'm_s_{idx}'] = g4['Masses'][:] * UNIT_MASS
        else:
            data[f'pos_s_{idx}'] = np.zeros((0, 3))
            data[f'vel_s_{idx}'] = np.zeros((0, 3))
            data[f'm_s_{idx}'] = np.zeros((0,))
    print(f"  snap {idx}: t={t_ma:5.1f} Ma | gaz={len(data[f'm_g_{idx}'])} ({data[f'm_g_{idx}'].sum():.3e} M_sun) | etoiles={len(data[f'm_s_{idx}'])} ({data[f'm_s_{idx}'].sum():.3e} M_sun)")

np.savez(dst_npz, **data)
print(f"Exporté -> {dst_npz}")
PYEOF
