export type ResponseData = {
  rate: number; unit: string; type: string; id: number; on: boolean; axis: string;
  series: Float32Array[]; min: number; max: number; lo: number; hi: number;
};
export function displayName(d: ResponseData): string;
export function explanation(d: ResponseData): string;
export function plotText(d: ResponseData, fraction: number): string;
export function scopeDraw(canvas: HTMLCanvasElement, d: ResponseData,
  options: { mini?: boolean; aspect?: number; cursor?: number | null }): void;
