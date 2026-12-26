// Mode 0, 12.5 MHz. Only the two hard-coded parameter sectors are addressable.
// Record: "HP01", generation, {~settings, settings}, CRC-32/MPEG-2 (MSB first).
module flash_store #(parameter POLL_LIMIT=400000)(
    input clk, so, save, input [15:0] requested,
    output reg cs_n=1, output reg sck=0, output si,
    output reg [23:0] id=0, output reg identified=0,
    output reg [15:0] settings=16'h0a04, output reg valid=0,
    output reg [3:0] status=0, output reg [7:0] ticket=0
);
    localparam BOOT=0, EMPTY=1, LOADED=2, BUSY=3, SAVED=4, FOREIGN=5, ERROR=6;
    localparam MAGIC=32'h48503031;
    localparam DELAY=0, ID=1, READ=2, CHECK=3, IDLE=4, MAKE=5,
               WREN=6, WEL=7, WRITE=8, POLL=9, VERIFY=10, WAIT_SPI=11,
               CHECK_WEL=12, CHECK_BUSY=13, CHECK_ID=14, CHECK_VERIFY=15,
               GAP=16, FINISH_SCAN=17;
    reg [4:0] state=DELAY, resume;
    reg [15:0] startup=0;
    reg [19:0] polls=0;
    reg slot=0, active=0, programming=0, preflight=0, locked=0;
    wire [23:0] address = slot ? 24'h201000 : 24'h200000;
    reg [31:0] generation=0;
    reg [95:0] payload=0, work=0;
    reg [31:0] digest=0;
    reg [6:0] count=0;

    function [31:0] crc_step;
        input [31:0] c;
        input b;
        crc_step = {c[30:0],1'b0} ^ ((c[31]^b) ? 32'h04c11db7 : 32'd0);
    endfunction
    function legal;
        input [15:0] p;
        legal = p[15:8]>=1 && p[15:8]<=30 && p[7:5]==0 &&
                (p[3:0]==1 || p[3:0]==2 || p[3:0]==4);
    endfunction

    // Capture at most the first 16 data bytes. Check every remaining sector bit.
    reg [159:0] tx=0;
    reg [127:0] rx=0;
    reg [15:0] bits=0, length=0;
    reg [31:0] check=0;
    reg half=0, clean=1;
    assign si=tx[159];
    task launch;
        input [159:0] data;
        input [15:0] size;
        input [4:0] next;
        begin
            tx<=data; length<=size; bits<=0; half<=0; rx<=0;
            check<=32'hffffffff; clean<=1; cs_n<=0;
            state<=WAIT_SPI; resume<=next;
        end
    endtask
    wire blank = (&rx) && clean;
    wire owned = rx[127:96]==MAGIC && clean;
    wire good = owned && rx[31:0]==check && rx[63:48]==~rx[47:32] && legal(rx[47:32]);
    wire [31:0] delta = rx[95:64]-generation;
    always @(posedge clk) begin
        case (state)
            WAIT_SPI: begin
                half<=~half;
                if (half) begin
                    if (bits==length) begin
                        cs_n<=1;
                        state<=GAP; bits<=0;
                    end else if (!sck) begin
                        sck<=1;
                        if (bits<160) rx<={rx[126:0],so};
                        else if (!so) clean<=0;
                        if (bits>=32 && bits<128) check<=crc_step(check,so);
                    end else begin
                        sck<=0;
                        bits<=bits+1'b1;
                        tx<={tx[158:0],1'b0};
                    end
                end
            end
            GAP: if (bits==3) state<=resume; else bits<=bits+1'b1;
            DELAY: if (&startup) state<=ID; else startup<=startup+1'b1;
            ID: launch({8'h9f,152'b0},32,CHECK_ID);
            CHECK_ID: begin
                id<=rx[23:0]; identified<=1;
                if (rx[23:0]==24'hef4017) state<=READ;
                else begin status<=ERROR; state<=IDLE; locked<=1; end
            end
            READ: launch({8'h03,address,128'b0},32800,CHECK);
            CHECK: begin
                if (preflight) begin
                    preflight<=0;
                    if (!blank && !(good || (owned && valid))) begin
                        status<=FOREIGN; locked<=1; state<=IDLE;
                    end else begin
                        programming<=blank;
                        state<=WREN;
                    end
                end else begin
                    if (!blank && !owned) locked<=1;
                    if (good && (!valid || (!delta[31] && delta!=0))) begin
                        valid<=1; active<=slot; generation<=rx[95:64]; settings<=rx[47:32];
                    end
                    if (!slot) begin slot<=1; state<=READ; end
                    else state<=FINISH_SCAN;
                end
            end
            FINISH_SCAN: begin
                status<=locked ? FOREIGN : (valid ? LOADED : EMPTY);
                state<=IDLE;
            end
            IDLE: if (save) begin
                ticket<=ticket+1'b1;
                if (locked || !legal(requested)) status<=locked ? FOREIGN : ERROR;
                else if (valid && settings==requested) status<=SAVED;
                else begin
                    slot<=valid ? ~active : 0;
                    payload<={MAGIC,generation+32'd1,~requested,requested};
                    work<={MAGIC,generation+32'd1,~requested,requested};
                    digest<=32'hffffffff; count<=0; status<=BUSY; state<=MAKE;
                end
            end
            MAKE: begin
                digest<=crc_step(digest,work[95]); work<={work[94:0],1'b0};
                count<=count+1'b1;
                if (count==95) begin preflight<=1; state<=READ; end
            end
            WREN: launch({8'h06,152'b0},8,WEL);
            WEL: launch({8'h05,152'b0},16,CHECK_WEL);
            CHECK_WEL: if (rx[1:0]==2'b10) state<=WRITE;
                       else begin status<=ERROR; state<=IDLE; end
            WRITE: begin
                polls<=0;
                if (programming) launch({8'h02,address,payload,digest},160,POLL);
                else launch({8'h20,address,128'b0},32,POLL);
            end
            POLL: launch({8'h05,152'b0},16,CHECK_BUSY);
            CHECK_BUSY: begin
                if (!rx[0]) state<=VERIFY;
                else if (polls>=POLL_LIMIT) begin locked<=1; status<=ERROR; state<=IDLE; end
                else begin polls<=polls+1'b1; state<=POLL; end
            end
            VERIFY: launch({8'h03,address,128'b0},32800,CHECK_VERIFY);
            CHECK_VERIFY: begin
                if (!programming && blank) begin programming<=1; state<=WREN; end
                else begin
                    if (programming && good && rx=={payload,digest}) begin
                        valid<=1; active<=slot; generation<=payload[63:32];
                        settings<=payload[15:0]; status<=SAVED;
                    end else status<=ERROR;
                    state<=IDLE;
                end
            end
            default: begin locked<=1; status<=ERROR; state<=IDLE; end
        endcase
    end
endmodule
