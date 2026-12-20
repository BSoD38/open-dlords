// Runs one function in Ghidra's emulator and saves a memory range afterwards.
// For tables the game builds in code instead of loading from a file.
// args: <function> <range-start> <length> <output-file>
import java.nio.file.Files;
import java.nio.file.Paths;

import ghidra.app.emulator.EmulatorHelper;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;

public class Emulate extends OdlScript {
    private static final long STACK_TOP = 0x7ff00000L;
    private static final long RETURN_SENTINEL = 0x7ffe0000L;
    private static final long STEP_LIMIT = 50_000_000L;

    @Override
    public void run() throws Exception {
        String[] arguments = getScriptArgs();
        Function function = resolveFunction(arguments[0]);
        Address rangeStart = currentProgram.getAddressFactory().getAddress(arguments[1]);
        int length = Integer.decode(arguments[2]);

        EmulatorHelper emulator = new EmulatorHelper(currentProgram);
        try {
            emulator.writeMemory(rangeStart, new byte[length]);
            emulator.writeRegister(emulator.getStackPointerRegister(), STACK_TOP);
            emulator.writeMemoryValue(toAddr(STACK_TOP), 4, RETURN_SENTINEL);
            emulator.writeRegister(emulator.getPCRegister(), function.getEntryPoint().getOffset());

            long steps = 0;
            while (emulator.getExecutionAddress().getOffset() != RETURN_SENTINEL) {
                if (!emulator.step(monitor) || ++steps > STEP_LIMIT) {
                    out("stopped at " + emulator.getExecutionAddress() + " after " + steps + " steps: "
                            + emulator.getLastError());
                    return;
                }
            }
            Files.write(Paths.get(arguments[3]), emulator.readMemory(rangeStart, length));
            out("returned " + emulator.readRegister("EAX") + " after " + steps + " steps; saved " + length
                    + " bytes from " + rangeStart);
        } finally {
            emulator.dispose();
        }
    }
}
