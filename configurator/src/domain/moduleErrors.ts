import type { ModuleScans, ScanCounts } from '../api/model';

export const errorsOf = (counts: Pick<ScanCounts, 'retries' | 'failures'>): number => counts.retries + counts.failures;

/** Not a percentage: a scan can take more than one retry */
export const errorsPer100Scans = (counts: ScanCounts): number => (counts.scans > 0 ? (errorsOf(counts) / counts.scans) * 100 : 0);

/** The worst first, compared to how often they are polled: buttons are polled more often than relays */
export const modulesWithErrors = (modules: ModuleScans[]): ModuleScans[] =>
  modules.filter((module) => errorsOf(module) > 0).sort((a, b) => errorsPer100Scans(b) - errorsPer100Scans(a) || a.address - b.address);

export const formatErrorRate = (per100: number): string => (per100 > 0 && per100 < 0.1 ? '< 0.1' : per100.toFixed(1));
