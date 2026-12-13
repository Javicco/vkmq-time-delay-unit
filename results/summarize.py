"""Reproduce the firmware figures of Sections 5.1-5.3 from the host-test outputs."""
import collections, statistics as st
TZ = [5650, 15400, 30750, 60000, 82000, 226000]; LIM = [4000, 11000, 22000, 48000, 60000, 175000]
L = [list(map(int, l.split())) for l in open('firmware_monte_carlo.txt')]
print('Monte Carlo (firmware): step, n, mean dev ms, sigma ms, max |dev| ms')
for s in range(6):
    d = [l[2] - TZ[s] for l in L if l[0] == s and l[3]]
    print(s + 1, len(d), round(st.mean(d), 3), round(st.pstdev(d), 2), max(abs(x) for x in d))
C = [l.split() for l in open('clock_campaign.txt') if l.startswith('cs')]
def cat(l):
    a = abs(float(l[2]) - 1) <= 5.0001e-5; b = 0.98 - 1e-9 <= float(l[3]) <= 1.02 + 1e-9
    return 'fault-free' if a and b else ('single' if a or b else 'double')
G = collections.defaultdict(list)
for l in C: G[cat(l)].append(l)
print('\nClock campaign: class, runs, energised, blocked, earliest ratio, below limit')
for k, S in G.items():
    en = [l for l in S if l[4] == '1']
    below = [l for l in en if int(l[5]) < LIM[int(l[1])]]
    print(k, len(S), len(en), len(S) - len(en), min(float(l[6]) for l in en), len(below))
