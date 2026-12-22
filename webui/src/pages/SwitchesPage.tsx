import { LtxGlobalConfig, LtxModelConfig } from '../msp/litetxEngine';
import { BTN_ACTION_NAMES } from '../lib/constants';
import { RadioActions } from '../hooks/useRadioActions';
import { useHardware } from '../components/HardwareContext';
import { buttonOptions } from '../lib/hardware';

interface SwitchesPageProps {
  section: 'switches' | 'buttons';
  modelCfg: LtxModelConfig;
  globalCfg: LtxGlobalConfig;
  pushModelUpdate: RadioActions['pushModelUpdate'];
  pushGlobalUpdate: RadioActions['pushGlobalUpdate'];
}

export function SwitchesPage({ section, modelCfg, globalCfg, pushModelUpdate, pushGlobalUpdate }: SwitchesPageProps) {
  const hw = useHardware();
  const actions = buttonOptions(BTN_ACTION_NAMES, hw);
  if (section === 'switches') {
    return (
      <div className="section-narrow">
        <div className="panel-box">
          <div className="comm-title" style={{ marginBottom: 12 }}>
            Physical Switches
          </div>
          {(
            [
              { label: 'SE (Default CH5)', idx: 4, isLever: false, isLatch: true },
              {
                label: hw.boardId === 'LR2' ? 'SA (Default CH5)' : 'SA (Default CH6)',
                idx: 0,
                isLever: false,
                isLatch: !!(hw.twoPosMask & 1),
              },
              {
                label: hw.boardId === 'LR2' ? 'SB (Default CH6)' : 'SB (Default CH7)',
                idx: 1,
                isLever: true,
                isLatch: false,
              },
              {
                label: hw.boardId === 'LR2' ? 'SC (Default CH7)' : 'SC (Default CH8)',
                idx: 2,
                isLever: true,
                isLatch: false,
              },
              {
                label: hw.boardId === 'LR2' ? 'SD (Default CH8)' : 'SD (Default CH9)',
                idx: 3,
                isLever: false,
                isLatch: !!(hw.twoPosMask & 8),
              },
            ] as const
          )
            .filter(({ idx }) => !!(hw.switchMask & (1 << idx)))
            .map(({ label, idx, isLever, isLatch }) => (
              <div key={label} className="setting-item">
                <span className="setting-label">{label}</span>
                {isLatch ? (
                  /* SE is push-to-lock: it latches physically, so it is always a 2-position switch */
                  <span style={{ fontWeight: 600, color: '#475569' }}>{idx === 4 ? '2-POS (push-lock)' : '2-POS'}</span>
                ) : (
                  <select
                    value={modelCfg.switchCfg[idx]}
                    onChange={(e) => {
                      const nextSw = [...modelCfg.switchCfg];
                      nextSw[idx] = +e.target.value;
                      pushModelUpdate({ ...modelCfg, switchCfg: nextSw });
                    }}
                  >
                    {isLever ? (
                      <>
                        <option value={1}>3-POS</option>
                        <option value={0}>2-POS</option>
                      </>
                    ) : (
                      <>
                        <option value={2}>Click</option>
                        <option value={3}>Single</option>
                        <option value={5}>Double</option>
                        <option value={4}>Hold</option>
                      </>
                    )}
                  </select>
                )}
              </div>
            ))}
        </div>
      </div>
    );
  }

  return (
    <div className="section-narrow">
      <div className="panel-box">
        <div className="comm-title" style={{ marginBottom: 12 }}>
          Programmable M &amp; Power Buttons
        </div>
        {(
          [
            ['mShortClick', 'M Short Click'],
            ['mDoubleClick', 'M Double Click'],
            ['pwrShortClick', 'Power Short Click'],
            ['pwrDoubleClick', 'Power Double Click'],
            ['comboMPlusPwr', 'M + Power Combo'],
          ] as [keyof LtxGlobalConfig, string][]
        ).map(([field, label]) => (
          <div key={field} className="setting-item">
            <span className="setting-label">{label}</span>
            <select
              value={globalCfg[field] as number}
              onChange={(e) => {
                pushGlobalUpdate({ ...globalCfg, [field]: +e.target.value });
              }}
            >
              {actions.map((a) => (
                <option key={a.id} value={a.id}>
                  {a.label}
                </option>
              ))}
            </select>
          </div>
        ))}
        <div className="setting-item">
          <span className="setting-label">M Long Hold</span>
          <div className="setting-control">
            <select
              value={globalCfg.mHoldMs || 2000}
              onChange={(e) => {
                pushGlobalUpdate({ ...globalCfg, mHoldMs: +e.target.value });
              }}
            >
              <option value={500}>0.5s</option>
              <option value={1000}>1s</option>
              <option value={1500}>1.5s</option>
              <option value={2000}>2s</option>
              <option value={3000}>3s</option>
              <option value={4000}>4s</option>
              <option value={5000}>5s</option>
              <option value={10000}>10s</option>
            </select>
            <select
              value={globalCfg.mLongHold}
              onChange={(e) => {
                pushGlobalUpdate({ ...globalCfg, mLongHold: +e.target.value });
              }}
            >
              {actions.map((a) => (
                <option key={a.id} value={a.id}>
                  {a.label}
                </option>
              ))}
            </select>
          </div>
        </div>
        <div className="setting-item">
          <span className="setting-label">Power On / Off Hold</span>
          <select
            value={globalCfg.powerHoldMs}
            onChange={(e) => {
              pushGlobalUpdate({ ...globalCfg, powerHoldMs: +e.target.value });
            }}
          >
            <option value={1500}>1.5 Seconds</option>
            <option value={2000}>2 Seconds</option>
            <option value={3000}>3 Seconds</option>
            <option value={4000}>4 Seconds</option>
            <option value={5000}>5 Seconds</option>
          </select>
        </div>
      </div>

      <div className="panel-box" style={{ marginTop: 18 }}>
        <div className="comm-title" style={{ marginBottom: 12 }}>
          {hw.rgb ? 'RGB Indicator' : 'LED Bar Display'}
        </div>
        <div className="setting-item">
          <span className="setting-label">LED Mode</span>
          <select
            value={globalCfg.ledMode}
            onChange={(e) => {
              pushGlobalUpdate({ ...globalCfg, ledMode: +e.target.value });
            }}
          >
            <option value={0}>Battery Level</option>
            <option value={1}>Signal Strength</option>
            <option value={2}>Active Model</option>
          </select>
        </div>
        {hw.rgb && (
          <div className="setting-note">
            The RGB button light replaces the LED bar. Battery level rises from red through yellow and green to cyan.
            Signal mode uses the same colours; blue means RF is off, and blinking yellow means waiting for a receiver.
            Low battery overrides the selected mode with two red flashes; a lost link flashes magenta. Startup warnings
            flash red, calibration flashes yellow, and Finder pulses green.
          </div>
        )}
        {globalCfg.ledMode === 2 && (
          <div className="setting-note">
            {hw.rgb
              ? 'The blue light flashes the active model number, then repeats.'
              : 'Model 1 to 3 light 1 to 3 LEDs. Model 4 and above light all 4 LEDs.'}
          </div>
        )}
      </div>
    </div>
  );
}
