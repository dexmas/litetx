import { createContext, useContext } from 'react';
import { DEFAULT_HARDWARE } from '../lib/hardware';

export const HardwareContext = createContext(DEFAULT_HARDWARE);
export const useHardware = () => useContext(HardwareContext);
