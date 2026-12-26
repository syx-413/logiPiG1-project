// W25Q64JV, mode 0. Single transaction after configuration.
// 50 MHz / 4 = 12.5 MHz. No general-purpose opcode or write path.
module flash_id(input sys_clk, input so, output reg cs_n = 1,
                output reg sck = 0, output reg si = 0,
                output reg [23:0] id = 0, output reg done = 0);
    reg [15:0] delay_count = 0;
    reg half = 0;
    reg [5:0] bit_no = 0;
    reg [7:0] command = 8'h9f;
    always @(posedge sys_clk) begin
        if (!(&delay_count)) delay_count <= delay_count + 1'b1;
        else if (!done) begin
            if (cs_n) begin
                cs_n <= 0;
                si <= command[7];
            end else begin
                half <= ~half;
                if (half) begin
                    if (bit_no == 32) begin
                        cs_n <= 1;
                        done <= 1;
                    end else if (!sck) begin
                        sck <= 1;
                        if (bit_no >= 8) id <= {id[22:0],so};
                    end else begin
                        sck <= 0;
                        bit_no <= bit_no + 1'b1;
                        command <= {command[6:0],1'b0};
                        si <= command[6];
                    end
                end
            end
        end
    end
endmodule
