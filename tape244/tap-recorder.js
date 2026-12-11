// Tape-244's timing check: passes on what the microphone hears, with the frame it arrived at
class TapRecorder extends AudioWorkletProcessor {
  process(inputs) {
    const x = inputs[0] && inputs[0][0];
    if (x) this.port.postMessage({ frame: currentFrame, data: x.slice() });
    return true;
  }
}
registerProcessor('tap-recorder', TapRecorder);
