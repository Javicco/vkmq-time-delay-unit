// BVMSh modeli — firmware/bvmsh_model.h bilan aynan bir xil
const M = (() => {
  const NSTEP = 6, RN = ["I", "II", "III", "IV", "V", "VI"];
  const T_NOM_MIN = [5.0, 13.5, 27.0, 54.0, 72.0, 200.0];
  const T_NOM_MAX = [6.3, 17.3, 34.5, 66.0, 92.0, 252.0];
  const T_U_MIN = [4.0, 11.0, 22.0, 48.0, 60.0, 175.0];
  const T_U_MAX = [8.0, 24.0, 47.0, 76.0, 115.0, 310.0];
  // TNK 0628-2023 2-jadval: RTU qabul oralig'i = T_U_MIN..T_U_MAX (18…25 °C, U nom ±10%)
  const TNK_T_LO = 18, TNK_T_HI = 25;
  const tnkPass = (s, tk) => s >= 0 && s < NSTEP && tk >= T_U_MIN[s] && tk <= T_U_MAX[s];
  const T_T_MIN = [3.6, 10.0, 20.0, 43.0, 54.0, 158.0];
  const T_T_MAX = [10.0, 30.0, 59.0, 106.0, 161.0, 496.0];
  const C_NOM = 25e-6, K_NOM = 0.5, T_REF_LO = 15, T_REF_HI = 25, T_LIM_LO = -50, T_LIM_HI = 60, U_TOL = 0.10;
  const R_LEAK = 20e6;
  const LN2 = Math.log(2);
  const tauNom = s => 0.5 * (T_NOM_MIN[s] + T_NOM_MAX[s]) / LN2;
  const rEkv = s => tauNom(s) / C_NOM;

  const TERM = ["31", "32", "33", "51", "52", "53", "71", "72", "73"];
  const T = Object.fromEntries(TERM.map((n, i) => [n, i]));
  const EDGES = [["51","71"],["71","73"],["31","52"],["52","53"],["53","72"],
                 ["51","52"],["31","53"],["51","53"],["31","72"],["72","73"],
                 ["51","73"],["31","71"],["71","72"],["53","73"]].map(([a, b]) => [T[a], T[b]]);
  const STEP_NET = [
    [2,0,0,1,2,2,1,2,1],[2,0,0,1,1,2,0,2,0],[2,0,0,1,0,1,0,2,2],
    [2,0,0,1,0,0,2,2,1],[2,0,0,0,0,1,2,2,1],[1,0,0,0,0,0,0,1,0]];   // VI: 31-72 (TNK 0628-2023, 2-jadval)
  const STEP_MASK = [0b11111, (1<<5)|(1<<6)|(1<<4), (1<<7)|(1<<8)|(1<<9),
                     (1<<10)|(1<<11)|(1<<12), (1<<13)|(1<<11)|(1<<12), (1<<8)];
  const STEP_JUMPERS = ["51-71-73, 31-52-53-72", "51-52, 31-53-72", "51-53, 31-72-73",
                        "51-73, 31-71-72", "53-73, 31-71-72", "31-72"];

  function nets(mask) {
    const r = TERM.map((_, i) => i);
    EDGES.forEach(([a, b], e) => {
      if (!(mask & (1 << e))) return;
      const ra = r[a], rb = r[b];
      if (ra !== rb) for (let i = 0; i < r.length; i++) if (r[i] === rb) r[i] = ra;
    });
    return r;
  }
  function stepFromSwitches(mask) {
    const r = nets(mask);
    for (let s = 0; s < NSTEP; s++) {
      let ok = true;
      for (let i = 0; i < 9 && ok; i++) for (let j = i + 1; j < 9; j++) {
        const a = r[i] === r[j], b = STEP_NET[s][i] !== 0 && STEP_NET[s][i] === STEP_NET[s][j];
        if (a !== b) { ok = false; break; }
      }
      if (ok) return s;
    }
    return -1;
  }

  const F = { GEN_STOP: 1, C_LEAK: 2, C_LOSS: 4, THY_DRIFT: 8, THY_DEAD: 16, DIODE_OPEN: 32, R_SHORT: 64, R_OPEN: 128 };
  const FAULTS = [
    ["F1", "O‘zgartkich to‘xtagan", "VT1/VT2 yoki Tr ishdan chiqqan, U₀ = 0"],
    ["F2", "Kondensator oqishi", "C ga parallel 20 MOm oqish qarshiligi"],
    ["F3", "C sig‘imi kamaygan", "Sig‘im 40% ga kamaygan (qurigan elektrolit)"],
    ["F4", "Tiratron U_yon siljigan", "Yonish kuchlanishi +20%"],
    ["F5", "Tiratron yonmaydi", "MTX-90 ishdan chiqqan"],
    ["F6", "To‘g‘rilagich diodi uzilgan", "Koprik yarim davrli rejimga o‘tgan"],
    ["F7", "Zaryad zanjirida tutashuv", "Sun’iy tutashuv: R_ekv ning yarmi shuntlangan"],
    ["F8", "Zaryad zanjiri uzilgan", "R uzilgan yoki C qisqa tutashgan"]];

  const baseTk = (s, u) => tauNom(s) * Math.log(1 / (1 - K_NOM / u));
  const gCold = s => 1.03 * T_T_MIN[s] / baseTk(s, 1 + U_TOL);
  const gHot = s => 0.97 * T_T_MAX[s] / baseTk(s, 1 - U_TOL);
  function tempFactor(s, t) {
    if (t < T_REF_LO) return 1 + (gCold(s) - 1) * (T_REF_LO - t) / (T_REF_LO - T_LIM_LO);
    if (t > T_REF_HI) return 1 + (gHot(s) - 1) * (t - T_REF_HI) / (T_LIM_HI - T_REF_HI);
    return 1;
  }

  // opts.rLeak — ixtiyoriy oqish qarshiligi (seriya tajribasi uchun)
  function simulate(step, uRel, t, faults, opts = {}) {
    const o = { fires: false, tk: 0, u0rel: 0, k: 0, tau: 0, g: 1, genOn: !(faults & F.GEN_STOP) && uRel > 0.5 };
    if (step < 0 || step >= NSTEP || !o.genOn) return o;
    let R = rEkv(step), C = C_NOM, U0 = uRel, Uy = K_NOM;
    if (faults & F.C_LOSS) C *= 0.6;
    if (faults & F.THY_DRIFT) Uy *= 1.2;
    if (faults & F.R_SHORT) R *= 0.5;
    let tau = R * C;
    if (faults & F.DIODE_OPEN) tau *= 2;
    const leak = (faults & F.C_LEAK) ? R_LEAK : opts.rLeak;
    if (leak) { const d = leak / (R + leak); U0 *= d; tau *= d; }
    o.u0rel = U0; o.tau = tau; o.g = tempFactor(step, t);
    if ((faults & F.THY_DEAD) || (faults & F.R_OPEN)) return o;
    const k = Uy / U0; o.k = k;
    if (k >= 0.999) return o;
    o.tk = o.g * tau * Math.log(1 / (1 - k));
    o.fires = true;
    return o;
  }

  function normWindow(s, uRel, t) {
    const w = { lo: 0, hi: 0, defined: false };
    if (s < 0 || s >= NSTEP) return w;
    const d = uRel - 1;
    if (d < -U_TOL - 1e-4 || d > U_TOL + 1e-4 || t < T_LIM_LO - 0.01 || t > T_LIM_HI + 0.01) return w;
    let lo = T_NOM_MIN[s], hi = T_NOM_MAX[s];
    if (d > 0) lo -= (T_NOM_MIN[s] - T_U_MIN[s]) * d / U_TOL;
    if (d < 0) hi += (T_U_MAX[s] - T_NOM_MAX[s]) * (-d) / U_TOL;
    if (t < T_REF_LO) lo += (T_T_MIN[s] - lo) * (T_REF_LO - t) / (T_REF_LO - T_LIM_LO);
    if (t > T_REF_HI) hi += (T_T_MAX[s] - hi) * (t - T_REF_HI) / (T_LIM_HI - T_REF_HI);
    return { lo, hi, defined: true };
  }

  const V = { OK: 0, WARN: 1, SHORT: 2, LONG: 3, NOPICK_GEN: 4, NOPICK: 5, JUMPER: 6, SUPPLY: 7, ENV: 8 };
  const VSHORT = ["NORMA", "OGOHLANTIRISH", "QISQA", "UZUN", "TORTILMADI-GEN", "TORTILMADI", "PEREMICHKA XATO", "TAMINOT", "HARORAT"];
  const VTEXT = ["Norma", "Ogohlantirish", "Kechikish qisqa", "Kechikish uzun", "Rele tortilmadi", "Rele tortilmadi",
                 "Peremichka xato", "Ta’minot normadan tashqari", "Harorat diapazondan tashqari"];
  const VCAUSE = [
    "Parametrlar pasport normasida.",
    "Normada, lekin zaxira 20% dan kam: profilaktik tekshiruv tavsiya etiladi.",
    "Ehtimoliy sabab: C sig‘imi kamaygan yoki zaryad zanjirida tutashuv.",
    "Ehtimoliy sabab: C oqishi, to‘g‘rilagich nosozligi (U₀ pasaygan) yoki tiratron U_yon oshgan.",
    "O‘zgartkich ishlamayapti: VT1/VT2, Tr, R1/VD5 ni tekshiring (iste’mol toki past).",
    "O‘zgartkich ishlaydi, lekin tiratron yonmadi: MTX-90, zaryad zanjiri uzilishi yoki C tutashuvi.",
    "Peremichkalar TNK 0628-2023 2-jadvalidagi birorta pog‘onaga mos emas.",
    "Ta’minot kuchlanishi ±10% dan tashqarida — norma aniqlanmagan.",
    "Harorat −50…+60 °C dan tashqarida — norma aniqlanmagan."];

  function diagnose(step, uRel, t, picked, measured, genOn) {
    const d = { v: V.OK, margin: 0, w: { lo: 0, hi: 0, defined: false } };
    if (step < 0) { d.v = V.JUMPER; return d; }
    if (Math.abs(uRel - 1) > U_TOL + 1e-4) { d.v = V.SUPPLY; return d; }
    if (t < T_LIM_LO || t > T_LIM_HI) { d.v = V.ENV; return d; }
    d.w = normWindow(step, uRel, t);
    if (!picked) { d.v = genOn ? V.NOPICK : V.NOPICK_GEN; return d; }
    if (measured < d.w.lo) { d.v = V.SHORT; return d; }
    if (measured > d.w.hi) { d.v = V.LONG; return d; }
    const half = (d.w.hi - d.w.lo) / 2, mid = (d.w.hi + d.w.lo) / 2;
    d.margin = 1 - Math.abs(measured - mid) / half;
    d.v = d.margin < 0.2 ? V.WARN : V.OK;
    return d;
  }
  function timeoutFor(step, uRel, t) {
    const s = step < 0 ? 5 : step, w = normWindow(s, uRel, t);
    return 1.5 * (w.defined ? w.hi : T_T_MAX[s]);
  }
  function slope(arr) {
    const n = arr.length; if (n < 4) return 0;
    let sx = 0, sy = 0, sxx = 0, sxy = 0;
    arr.forEach((y, x) => { sx += x; sy += y; sxx += x * x; sxy += x * y; });
    const den = n * sxx - sx * sx; return den ? (n * sxy - sx * sy) / den : 0;
  }
  function runsToLimit(arr, w) {
    const s = slope(arr); if (arr.length < 4 || Math.abs(s) < 1e-6 || !w.defined) return -1;
    const r = ((s > 0 ? w.hi : w.lo) - arr[arr.length - 1]) / s; return r > 0 ? Math.floor(r) : 0;
  }
  return { NSTEP, RN, TERM, EDGES, STEP_MASK, STEP_JUMPERS, FAULTS, F, V, VSHORT, VTEXT, VCAUSE,
           T_NOM_MIN, T_NOM_MAX, T_U_MIN, T_U_MAX, T_T_MIN, T_T_MAX, C_NOM, K_NOM,
           tauNom, rEkv, stepFromSwitches, tnkPass, TNK_T_LO, TNK_T_HI, nets, simulate, normWindow, diagnose, timeoutFor, slope, runsToLimit, gCold, gHot };
})();
if (typeof module !== "undefined") module.exports = M;
