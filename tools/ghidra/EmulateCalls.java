// Calls one function in Ghidra's emulator over a block of memory read from a file, once for each
// line of a file of arguments, and saves the block afterwards. For comparing our own code with
// a routine of the game on inputs of our making.
// args: <function> <block-address> <block-file> <calls-file> <output-file>
//       [<address> <length> <file>] to save another range as well
// Each line of the calls file holds the words the function finds on its stack, in hexadecimal.
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.List;

import ghidra.app.emulator.EmulatorHelper;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;

public class EmulateCalls extends OdlScript {
    private static final long STACK_TOP = 0x7ff00000L;
    private static final long RETURN_SENTINEL = 0x7ffe0000L;
    private static final long STEP_LIMIT = 5_000_000L;

    @Override
    public void run() throws Exception {
        String[] arguments = getScriptArgs();
        Function function = resolveFunction(arguments[0]);
        Address block = currentProgram.getAddressFactory().getAddress(arguments[1]);
        byte[] contents = Files.readAllBytes(Paths.get(arguments[2]));
        List<String> calls = Files.readAllLines(Paths.get(arguments[3]));

        EmulatorHelper emulator = new EmulatorHelper(currentProgram);
        try {
            emulator.writeMemory(block, contents);
            int made = 0;
            for (String call : calls) {
                if (call.isBlank()) {
                    continue;
                }
                emulator.writeRegister(emulator.getStackPointerRegister(), STACK_TOP);
                emulator.writeMemoryValue(toAddr(STACK_TOP), 4, RETURN_SENTINEL);
                long slot = STACK_TOP + 4;
                for (String word : call.trim().split("\\s+")) {
                    emulator.writeMemoryValue(toAddr(slot), 4, Long.parseLong(word, 16));
                    slot += 4;
                }
                emulator.writeRegister(emulator.getPCRegister(), function.getEntryPoint().getOffset());
                long steps = 0;
                while (emulator.getExecutionAddress().getOffset() != RETURN_SENTINEL) {
                    if (!emulator.step(monitor) || ++steps > STEP_LIMIT) {
                        out("call " + made + " stopped at " + emulator.getExecutionAddress() + " after " + steps
                                + " steps: " + emulator.getLastError());
                        return;
                    }
                }
                ++made;
            }
            Files.write(Paths.get(arguments[4]), emulator.readMemory(block, contents.length));
            if (arguments.length > 7) {
                Address also = currentProgram.getAddressFactory().getAddress(arguments[5]);
                Files.write(Paths.get(arguments[7]), emulator.readMemory(also, Integer.decode(arguments[6])));
            }
            out("made " + made + " calls; saved " + contents.length + " bytes from " + block);
        } finally {
            emulator.dispose();
        }
    }
}
