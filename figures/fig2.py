import json
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
import numpy as np

plt.rcParams.update({'font.family': 'Liberation Serif', 'font.size': 7, 'axes.linewidth': 0.6,
                     'xtick.major.width': 0.6, 'ytick.major.width': 0.6})
GREY, ACC, LIGHT = '#8c8c8c', '#1f5fa8', '#e6e6e6'

steps = ['I', 'II', 'III', 'IV', 'V', 'VI']
bvmsh = [71.7, 89.0, 86.1, 71.4, 90.5, 112.9]      # max deviation, % (model, U ±10 %, T −50…+60 °C)
tdu = [0.023, 0.011, 0.008, 0.007, 0.006, 0.005]

fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(2.95, 3.75), gridspec_kw={'height_ratios': [1, 1.05]})

x = np.arange(len(steps)); w = 0.38
ax1.bar(x - w / 2, bvmsh, w, color=GREY, label='BVMSh (RC + thyratron)')
ax1.bar(x + w / 2, tdu, w, color=ACC, label='Proposed unit')
ax1.set_yscale('log'); ax1.set_ylim(0.002, 30000)
ax1.set_yticks([0.01, 0.1, 1, 10, 100], ['0.01', '0.1', '1', '10', '100']); ax1.minorticks_off()
ax1.set_xticks(x, steps); ax1.set_xlabel('Delay step')
ax1.set_ylabel('Max. deviation, %')
for i, (b, d) in enumerate(zip(bvmsh, tdu)):
    ax1.text(i - w / 2, b * 1.25, f'{b:.0f}', ha='center', va='bottom', fontsize=6)
    ax1.text(i + w / 2, d * 1.25, f'{d:.3f}'.rstrip('0'), ha='center', va='bottom', fontsize=5.5, rotation=90)
ax1.legend(frameon=False, fontsize=6.5, loc='upper left', ncol=2, handlelength=1.0, columnspacing=0.6)
ax1.set_title('(a)', fontsize=7, loc='left')
for s in ('top', 'right'): ax1.spines[s].set_visible(False)

d = json.load(open('mc_5.json'))
bv = np.array(d['bv']); vk = np.array(d['vk'])
ax2.axvspan(175, 310, color=LIGHT, zorder=0)
ax2.text(258, 0.40, 'TNK window\n175–310 s', transform=ax2.get_xaxis_transform(), ha='left', va='top', fontsize=6.3)
bins = np.arange(145, 505, 10)
below = int((bv < 175).sum())
ax2.hist(bv[bv >= 175], bins=bins, color=GREY, zorder=2, label='BVMSh model, σ = 26.9 %')
ax2.hist(bv[bv < 175], bins=bins, color='#3a3a3a', zorder=2, label=f'BVMSh < 175 s: {below} of 1000')
ax2.axvline(226, color=ACC, lw=1.6, zorder=3, label='Proposed: 226.00 s, σ = 6.5 ms')
ax2.set_ylim(0, 165)
ax2.set_xlabel('Delay at step VI, s'); ax2.set_ylabel('Number of samples')
ax2.set_xlim(140, 500)
ax2.legend(frameon=False, fontsize=6.3, loc='upper right', handlelength=1.0)
ax2.set_title('(b)', fontsize=7, loc='left')
for s in ('top', 'right'): ax2.spines[s].set_visible(False)

fig.tight_layout(pad=0.3, h_pad=0.8)
fig.savefig('fig2c.png', dpi=400)
print('below', below)
