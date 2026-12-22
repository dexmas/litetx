import { useState } from 'react';
import { LtxGlobalConfig, LtxLiveStatus } from '../msp/litetxEngine';
import { RadioActions } from '../hooks/useRadioActions';
import { Radio } from '../hooks/useRadio';

interface BatteryCalibrationPanelProps {
  status: LtxLiveStatus;
  globalCfg: LtxGlobalConfig;
  pushGlobalUpdate: RadioActions['pushGlobalUpdate'];
  setNotice: Radio['setNotice'];
}

export function BatteryCalibrationPanel({
  status,
  globalCfg,
  pushGlobalUpdate,
  setNotice,
}: BatteryCalibrationPanelProps) {
  const [measuredVolts, setMeasuredVolts] = useState('');
  const [busy, setBusy] = useState(false);
  const measuredMv = Math.round(Number(measuredVolts) * 1000);
  const scale = globalCfg.vbatScaleMv >= 500 && globalCfg.vbatScaleMv <= 2000 ? globalCfg.vbatScaleMv : 1000;
  const nextScale = status.vbatMv > 0 ? Math.round((scale * measuredMv) / status.vbatMv) : 0;
  const valid = measuredMv >= 2500 && measuredMv <= 12000 && nextScale >= 500 && nextScale <= 2000;

  const apply = async (value: number) => {
    setBusy(true);
    try {
      if (await pushGlobalUpdate({ ...globalCfg, vbatScaleMv: value })) {
        setMeasuredVolts('');
        setNotice('Battery calibration applied. Allow the voltage to settle, then click Save changes to keep it.');
      }
    } finally {
      setBusy(false);
    }
  };

  return (
    <div className="panel-box section-narrow">
      <div className="comm-title" style={{ marginBottom: 12 }}>
        Battery Calibration
      </div>
      <div className="setting-item">
        <span className="setting-label">Radio voltage</span>
        <span style={{ fontWeight: 700 }}>{(status.vbatMv / 1000).toFixed(3)} V</span>
      </div>
      <div className="setting-item">
        <label className="setting-label" htmlFor="battery-meter-voltage">
          Measured voltage
        </label>
        <div className="setting-control">
          <input
            id="battery-meter-voltage"
            type="number"
            min={2.5}
            max={12}
            step={0.001}
            value={measuredVolts}
            placeholder="8.370"
            disabled={busy}
            onChange={(e) => setMeasuredVolts(e.target.value)}
            style={{ width: 100 }}
          />
          <span>V</span>
        </div>
      </div>
      <div className="setting-item">
        <span className="setting-label">Correction</span>
        <span>
          {(scale / 1000).toFixed(3)}
          {valid ? ` → ${(nextScale / 1000).toFixed(3)}` : ''}
        </span>
      </div>
      <div style={{ display: 'flex', gap: 8, flexWrap: 'wrap' }}>
        <button className="small-btn" disabled={busy || !valid} onClick={() => apply(nextScale)}>
          {busy ? 'Applying...' : 'Apply Calibration'}
        </button>
        <button className="small-btn ghost" disabled={busy || scale === 1000} onClick={() => apply(1000)}>
          Reset Battery Calibration
        </button>
      </div>
      {measuredVolts && !valid && (
        <div className="setting-note">Enter 2.500–12.000 V. The supported correction range is 0.500–2.000.</div>
      )}
      <div className="setting-note">
        Measure across the battery terminals with a multimeter while the radio is on. Keep the same power and RF state
        while measuring and applying calibration. After applying, wait a few seconds and compare the readings again.
        Click Save changes to retain the correction after power-off.
      </div>
    </div>
  );
}
