`timescale 1ns/1ps
module harmonic_tb;
    reg sys_clk=0, inject=0, cs_n=1, sck=0;
    reg so=0, mosi=0;
    wire [3:0] qio;
    wire miso=qio[1];
    reg [3:0] out4=0;
    reg release_bus=0, drive4=0;
    assign qio=release_bus ? 4'bzzzz : drive4 ? out4 : {3'bzzz,mosi};
    wire fcs, fclk, si;
    harmonic dut(sys_clk,inject,cs_n,sck,qio,so,fcs,fclk,si);
    localparam [23:0] ID=24'hef4017;
    reg [23:0] device=ID;
    integer bits=0, writes=0, erases=0, busy=0;
    reg wel=0;
    reg [7:0] op;
    reg [23:0] addr;
    reg [127:0] mem[0:1], incoming;
    reg foreign_tail=0;
    initial begin mem[0]=~128'b0; mem[1]=~128'b0; end
    always @(negedge fcs) begin
        bits=0; op=0; addr=0;
        if (fclk) $fatal(1,"mode");
    end
    always @(posedge fclk) begin
        if (bits<8) op={op[6:0],si};
        else if (bits<32) addr={addr[22:0],si};
        else if (bits<160) incoming={incoming[126:0],si};
        bits=bits+1;
        if (bits==32 && (op==3 || op==2 || op==32) &&
            addr!==24'h200000 && addr!==24'h201000) $fatal(1,"bad address");
    end
    always @(negedge fclk) begin
        so=0;
        if (bits>=8 && op==8'h9f && bits<32) so=device[31-bits];
        if (op==5 && bits==14) so=wel;
        if (op==5 && bits==15) so=busy!=0;
        if (op==3 && bits>=32) begin
            if (bits<160) so=mem[addr[12]][159-bits];
            else so=!(foreign_tail && bits==32799);
        end
    end
    always @(posedge fcs) if (bits!=0) begin
        case (op)
            8'h9f: if (bits!=32) $fatal(1,"id");
            3: if (bits!=32800) $fatal(1,"short read");
            6: wel=1;
            5: if (busy) busy=busy-1;
            8'h20: begin
                if (!wel || busy || bits!=32) $fatal(1,"erase");
                mem[addr[12]]=~128'b0; wel=0; busy=3; erases=erases+1;
            end
            2: begin
                if (!wel || busy || bits!=160) $fatal(1,"write");
                mem[addr[12]]=mem[addr[12]] & incoming;
                wel=0; busy=2; writes=writes+1;
            end
            default: $fatal(1,"unexpected opcode %h",op);
        endcase
    end
    reg [79:0] result;
    task control;
        input [15:0] opcode, p;
        reg [79:0] tx;
        integer b;
        begin
            tx={16'hc35a,opcode,p,~p,16'h5ac3};
            cs_n=0; #330;
            for(b=79;b>=0;b=b-1) begin
                mosi=tx[b]; #530; sck=1; result[b]=miso; #530; sck=0;
            end
            #200; cs_n=1; mosi=0; #600;
            if (result[63:48]!==16'hda7a || result[15:0]!==(16'hda7a^result[47:32]^result[31:16]))
                $fatal(1,"bad response %h",result);
        end
    endtask
    task header;
        input [7:0] op8;
        integer b;
        begin
            for(b=7;b>=0;b=b-1) begin
                mosi=op8[b]; #133 sck=1; #134 sck=0;
            end
            #200;
        end
    endtask
    task qstore;
        input [15:0] p;
        input integer clocks;
        reg [79:0] tx;
        integer b;
        begin
            tx={16'hc35a,16'h53ac,p,~p,16'h5ac3};
            cs_n=0; #300; header(8'h64);
            drive4=1;
            for (b=0;b<clocks;b=b+1) begin
                out4=tx[64-16*(b/4)+4*((b%4)^1) +: 4];
                #133;
                if (qio!==out4) $fatal(1,"write contention");
                sck=1; #134 sck=0;
            end
            #200 cs_n=1; drive4=0; mosi=0; #600;
        end
    endtask
    task persist;
        input [15:0] p;
        begin
            qstore(p,20);
            wait(dut.status!=3);
            control(16'h5244,0);
            if (result[39:32]!==8'h94 || result[31:16]!==p) $fatal(1,"save %h",result);
        end
    endtask
    task rescan;
        begin
            @(negedge sys_clk);
            dut.store.state=1; dut.store.valid=0; dut.store.slot=0;
            dut.store.locked=0; dut.store.status=0;
            wait(dut.status!=0);
        end
    endtask
    always #10 sys_clk=~sys_clk;
    integer i,j,k,expected;
    real angle;
    reg [15:0] word_in, check;
    initial begin
        for (k=0;k<2;k=k+1) begin
            inject=k;
            wait(dut.ready);
            #117 cs_n=0;
            #300;
            if(k) begin
                header(8'he5);
                release_bus=1;
                for(j=0;j<4;j=j+1) begin
                    #133;
                    if(qio!==4'bzzzz) $fatal(1,"turnaround");
                    sck=1; #134 sck=0;
                end
            end
            check=0;
            for(i=0;i<134;i=i+1) begin
                if(k) begin
                    for(j=0;j<4;j=j+1) begin
                        #133 sck=1;
                        word_in[4*(j^1) +: 4]=qio;
                        #134 sck=0;
                    end
                end else for(j=15;j>=0;j=j-1) begin
                    #530 sck=1;
                    word_in[j]=miso;
                    #530 sck=0;
                end
                case(i)
                    0: expected=16'hA55A;
                    1: expected=k;
                    130: expected=check;
                    131: expected=16'h5AA5;
                    132: expected={8'h9f,ID[23:16]};
                    133: expected=ID[15:0];
                    default: begin
                        angle=6.283185307179586*(i-2)/128;
                        expected=$rtoi(10000*$sin(angle)+k*2000*$sin(5*angle));
                        check={check[14:0],check[15]} ^ word_in;
                    end
                endcase
                if (i<2 || i>=130) begin
                    if (word_in!==expected[15:0]) $fatal(1,"bad framing %d",i);
                end else if (^word_in===1'bx || $signed(word_in)-expected>2 || expected-$signed(word_in)>2)
                    $fatal(1,"sample %d got %d expected %d",i,$signed(word_in),expected);
            end
            #300 cs_n=1; release_bus=0; mosi=0;
            #300;
            if(miso!==1'bz) $fatal(1,"MISO not released");
            $display("PASS mode %d",k);
        end
        wait(dut.status!=0);
        control(16'h5244,0);
        if (result[39:32]!==8'h81 || writes || erases) $fatal(1,"boot");
        qstore(16'h1912,19);
        if (dut.ticket!=0) $fatal(1,"partial frame");
        control(16'h53ac,16'hff07);
        if (dut.status!=6 || writes!=0) $fatal(1,"invalid request");
        persist(16'h1912);
        persist(16'h1912);
        if (writes!=1 || erases!=0) $fatal(1,"dedup");
        persist(16'h0a04);
        persist(16'h1511);
        if (writes!=3 || erases!=1) $fatal(1,"rotation");
        rescan;
        if (dut.status!=2 || dut.stored!=16'h1511) $fatal(1,"restore");
        mem[0][0]=~mem[0][0];
        rescan;
        if (dut.stored!=16'h0a04 || !dut.has_record) $fatal(1,"CRC fallback");
        foreign_tail=1;
        control(16'h53ac,16'h0c04);
        wait(dut.status!=3);
        if (dut.status!=5 || writes!=3 || erases!=1) $fatal(1,"foreign sector");
        device=24'hffffff;
        rescan;
        if (dut.status!=6) $fatal(1,"unknown chip");
        $display("PASS settings, rotation, readback, CRC fallback and protection");
        $finish;
    end
    initial #200000000 $fatal(1,"timeout");
endmodule
