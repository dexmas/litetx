export interface RadioHardware {
  boardId: string;
  pot: boolean;
  trims: boolean;
  elrs: boolean;
  passthrough: boolean;
  rgb: boolean;
  bluetoothMirror: boolean;
  romDfu: boolean;
  haptic: boolean;
  rgbStatus: boolean;
  switchMask: number;
  twoPosMask: number;
  threePosMask: number;
  batteryEmptyMv: number;
  batteryFullMv: number;
  crsfBaud: number;
}

export const DEFAULT_HARDWARE: RadioHardware = {
  boardId: 'T8L',
  pot: true,
  trims: true,
  elrs: true,
  passthrough: true,
  rgb: false,
  bluetoothMirror: false,
  romDfu: false,
  haptic: false,
  rgbStatus: false,
  switchMask: 31,
  twoPosMask: 16,
  threePosMask: 6,
  batteryEmptyMv: 5765,
  batteryFullMv: 8400,
  crsfBaud: 921600,
};

export function unpackHardware(payload: Uint8Array, boardId: string): RadioHardware {
  if (payload.length < 14 || payload[0] !== 1) return { ...DEFAULT_HARDWARE, boardId };
  const dv = new DataView(payload.buffer, payload.byteOffset, payload.byteLength);
  const flags = payload[1];
  return {
    boardId,
    pot: !!(flags & 1),
    trims: !!(flags & 2),
    elrs: !!(flags & 4),
    passthrough: !!(flags & 8),
    rgb: !!(flags & 16),
    bluetoothMirror: !!(flags & 32),
    romDfu: !!(flags & 64),
    haptic: !!(payload[5] & 1),
    rgbStatus: !!(payload[5] & 2),
    switchMask: payload[2],
    twoPosMask: payload[3],
    threePosMask: payload[4],
    batteryEmptyMv: dv.getUint16(6, true),
    batteryFullMv: dv.getUint16(8, true),
    crsfBaud: dv.getUint32(10, true),
  };
}

export function sourceAvailable(id: number, hw: RadioHardware): boolean {
  if (id === 5) return hw.pot;
  if (id >= 6 && id <= 10) return !!(hw.switchMask & (1 << (id - 6)));
  return true;
}

export function switchAvailable(id: number, hw: RadioHardware): boolean {
  const base = id & 0x7f;
  const index = base <= 2 ? 0 : base <= 5 ? 1 : base <= 8 ? 2 : base <= 10 ? 3 : 4;
  return base === 0 || base > 12 || !!(hw.switchMask & (1 << index));
}

export function sourceName(id: number, label: string, hw: RadioHardware): string {
  if (!hw.pot && id === 18) return 'I5';
  if (hw.boardId === 'LR2' && id >= 35 && id <= 40) {
    return id <= 38 ? `CH${id - 30} (${['SA', 'SB', 'SC', 'SD'][id - 35]})` : `CH${id - 30}`;
  }
  return label;
}

export function buttonOptions(options: { id: number; label: string }[], hw: RadioHardware) {
  return options
    .filter((option) => (option.id !== 4 || hw.elrs) && (option.id !== 12 || hw.passthrough))
    .map((option) => ({
      ...option,
      label: (hw.elrs
        ? option.label
        : option.label.replace('ELRS Bind', 'Crossfire Bind').replace('ELRS Finder', 'Model Finder')
      ).replace('Mute Buzzer', hw.haptic ? 'Mute Vibration' : 'Mute Buzzer'),
    }));
}
