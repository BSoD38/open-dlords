// Prints the instructions in an address range.
// args: <start> <end>
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Instruction;

public class Disasm extends OdlScript {
    @Override
    public void run() throws Exception {
        String[] arguments = getScriptArgs();
        Address start = currentProgram.getAddressFactory().getAddress(arguments[0]);
        Address end = currentProgram.getAddressFactory().getAddress(arguments[1]);
        Instruction instruction = getInstructionContaining(start);
        if (instruction == null) {
            instruction = getInstructionAfter(start);
        }
        while (instruction != null && instruction.getAddress().compareTo(end) <= 0) {
            out(instruction.getAddress() + "  " + instruction);
            instruction = instruction.getNext();
        }
    }
}
